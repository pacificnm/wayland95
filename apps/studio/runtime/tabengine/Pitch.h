#pragma once

#include <string>
#include <vector>

// The pitch of one note in a stretch of sound, for a tuner. No Qt.
namespace tabengine {

struct Pitch
{
    double frequency = 0.0;  // Hz, 0: no clear pitch
    double confidence = 0.0; // 0..1
};

// YIN (de Cheveigné and Kawahara, 2002): how much the sound differs from
// itself a little later, for each delay; the first delay where it hardly does
// is the period.
class PitchFinder
{
public:
    explicit PitchFinder(double sampleRate, double lowest = 30.0, double highest = 1400.0);
    int window() const noexcept { return m_window + m_most; } // samples find() needs
    Pitch find(const float *samples);

private:
    double m_rate;
    int m_window, m_least, m_most; // samples compared; the shortest and longest periods
    std::vector<double> m_difference;
};

double midiOf(double frequency, double a4 = 440.0);  // 69.0 is A4; parts of a semitone too
double frequencyOf(double midi, double a4 = 440.0);
std::string noteName(int midi); // "C#", without its octave
inline int octaveOf(int midi) { return (midi >= 0 ? midi / 12 : (midi - 11) / 12) - 1; } // 60 is C4

} // namespace tabengine
