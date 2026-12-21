#include "tabengine/Transpose.h"

#include <algorithm>

namespace tabengine {

namespace {

const char *const kSharps[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
const char *const kFlats[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};

// A note's name at `at`: its pitch class (-1: there isn't one) and how long it is.
std::pair<int, std::size_t> noteAt(const std::string &s, std::size_t at)
{
    static constexpr int kLetters[7] = {9, 11, 0, 2, 4, 5, 7}; // A to G
    if (at >= s.size() || s[at] < 'A' || s[at] > 'G')
        return {-1, 0};
    const int pc = kLetters[s[at] - 'A'];
    if (s.compare(at + 1, 1, "#") == 0)
        return {(pc + 1) % 12, 2};
    if (s.compare(at + 1, 3, "\u266F") == 0)
        return {(pc + 1) % 12, 4};
    if (s.compare(at + 1, 1, "b") == 0)
        return {(pc + 11) % 12, 2};
    if (s.compare(at + 1, 3, "\u266D") == 0)
        return {(pc + 11) % 12, 4};
    return {pc, 1};
}

} // namespace

std::string transposedChord(const std::string &name, int semitones, bool flats)
{
    const auto to = [&](int pc) { return std::string((flats ? kFlats : kSharps)[((pc + semitones) % 12 + 12) % 12]); };
    const auto [root, length] = noteAt(name, 0);
    if (root < 0)
        return name;
    std::string rest = name.substr(length);
    if (const std::size_t slash = rest.rfind('/'); slash != std::string::npos)
        if (const auto [bass, size] = noteAt(rest, slash + 1); bass >= 0)
            rest = rest.substr(0, slash + 1) + to(bass) + rest.substr(slash + 1 + size);
    return to(root) + rest;
}

Score transposed(const Score &score, int semitones)
{
    Score s = score;
    if (semitones == 0)
        return s;
    for (MasterBar &bar : s.bars) { // a semitone up is seven sharps more, or five flats
        int key = ((bar.key + 7 * semitones) % 12 + 12) % 12;
        bar.key = key > 6 ? key - 12 : key;
    }
    const bool flats = !s.bars.empty() && s.bars.front().key < 0;
    for (ScoreTrack &track : s.tracks) {
        if (track.drums)
            continue;
        for (Chord &chord : track.chords) {
            chord.name = transposedChord(chord.name, semitones, flats);
            chord.frets.clear();
        }
        for (ScoreBar &bar : track.bars)
            for (auto &voice : bar.voices)
                for (ScoreBeat &beat : voice)
                    for (ScoreNote &note : beat.notes) {
                        note.pitch = std::clamp(note.pitch + semitones, 0, 127);
                        note.fret += semitones;
                        const auto taken = [&](int string) {
                            return std::any_of(beat.notes.begin(), beat.notes.end(), [&](const ScoreNote &n) { return &n != &note && n.string == string; });
                        };
                        for (int lower = note.string - 1; note.fret < 0 && lower >= 0; --lower) {
                            if (note.string >= int(track.tuning.size()) || taken(lower))
                                continue;
                            const int fret = note.fret + track.tuning[std::size_t(note.string)] - track.tuning[std::size_t(lower)];
                            if (fret >= 0) {
                                note.string = lower;
                                note.fret = fret;
                            }
                        }
                        if (note.fret < 0)
                            note.fret += 12;
                    }
    }
    return s;
}

} // namespace tabengine
