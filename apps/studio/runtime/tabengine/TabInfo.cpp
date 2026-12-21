#include "tabengine/TabInfo.h"

#include <algorithm>
#include <cctype>

namespace tabengine {

std::string instrumentFamily(const ScoreTrack &track)
{
    if (track.drums)
        return "Drums";
    const int p = track.program;
    std::string family = "Other";
    if (p >= 0 && p <= 7) family = "Keys"; // pianos
    else if (p >= 16 && p <= 23) family = "Keys"; // organs
    else if (p >= 24 && p <= 31) family = "Guitar";
    else if (p >= 32 && p <= 39) family = "Bass";
    else if (p == 50 || p == 51) family = "Keys"; // "synth strings": a synthesizer's part
    else if (p >= 40 && p <= 49) family = "Strings";
    else if (p >= 52 && p <= 54) family = "Vocals";
    else if (p >= 56 && p <= 79) family = "Winds";
    else if (p >= 80 && p <= 103) family = "Keys"; // synths
    else if (p == 105 || p == 106) family = "Guitar"; // banjo, shamisen
    if (family != "Other" && family != "Keys")
        return family;
    std::string name = track.name;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    const auto has = [&](const char *word) { return name.find(word) != std::string::npos; };
    if (has("bass")) return "Bass";
    if (has("guitar") || has("gtr")) return "Guitar";
    if (has("vocal") || has("voice") || has("vox")) return "Vocals";
    if (has("drum")) return "Drums";
    return family;
}

std::string instrumentFamilies(const Score &score)
{
    std::vector<std::string> seen;
    std::string out;
    for (const ScoreTrack &t : score.tracks) {
        const std::string family = instrumentFamily(t);
        if (std::find(seen.begin(), seen.end(), family) != seen.end())
            continue;
        seen.push_back(family);
        out += (out.empty() ? "" : ", ") + family;
    }
    return out;
}

std::string tuningNotes(const std::vector<int> &tuning)
{
    static const char *const kNames[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    std::string out;
    for (const int pitch : tuning)
        out += (out.empty() ? "" : " ") + std::string(kNames[((pitch % 12) + 12) % 12]);
    return out;
}

std::string tuningLabel(const std::vector<int> &tuning)
{
    static const struct
    {
        std::vector<int> pitches;
        const char *name;
    } kKnown[] = {
        {{40, 45, 50, 55, 59, 64}, "Standard"},
        {{38, 45, 50, 55, 59, 64}, "Drop D"},
        {{39, 44, 49, 54, 58, 63}, "Eb Standard"},
        {{38, 43, 48, 53, 57, 62}, "D Standard"},
        {{37, 44, 49, 54, 58, 63}, "Drop C#"},
        {{36, 43, 48, 53, 57, 62}, "Drop C"},
        {{38, 45, 50, 55, 57, 62}, "DADGAD"},
        {{38, 43, 50, 55, 59, 62}, "Open G"},
        {{38, 45, 50, 54, 57, 62}, "Open D"},
        {{35, 40, 45, 50, 54, 59}, "B Standard"},
        {{35, 40, 45, 50, 55, 59, 64}, "7-string Standard"},
        {{28, 33, 38, 43}, "Standard"}, // bass
    };
    for (const auto &k : kKnown)
        if (k.pitches == tuning)
            return k.name;
    return {};
}

} // namespace tabengine
