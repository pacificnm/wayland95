#include "tabengine/Lyrics.h"

#include <algorithm>

namespace tabengine {

namespace {

std::vector<std::string> syllables(const std::string &line)
{
    std::vector<std::string> out;
    std::string now;
    bool bracket = false;
    const auto end = [&]() {
        if (!now.empty())
            out.push_back(now);
        now.clear();
    };
    for (const char c : line) {
        if (bracket) {
            bracket = c != ']';
        } else if (c == '[') {
            end();
            bracket = true;
        } else if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
            end();
        } else if (c == '-') {
            if (!now.empty()) {
                now += '-';
                end();
            }
        } else {
            now += c == '+' ? ' ' : c;
        }
    }
    end();
    return out;
}

} // namespace

void spreadLyrics(ScoreTrack &track)
{
    if (track.lyrics.empty())
        return;
    for (const ScoreBar &bar : track.bars)
        for (const auto &voice : bar.voices)
            for (const ScoreBeat &beat : voice)
                if (!beat.lyrics.empty())
                    return;
    for (std::size_t line = 0; line < track.lyrics.size(); ++line) {
        const std::vector<std::string> words = syllables(track.lyrics[line].text);
        std::size_t next = 0;
        for (std::size_t m = std::size_t(std::max(0, track.lyrics[line].bar)); m < track.bars.size() && next < words.size(); ++m) {
            if (track.bars[m].voices.empty())
                continue;
            for (ScoreBeat &beat : track.bars[m].voices.front()) {
                if (beat.notes.empty() || beat.grace)
                    continue;
                if (next == words.size())
                    break;
                if (beat.lyrics.size() <= line)
                    beat.lyrics.resize(line + 1);
                beat.lyrics[line] = words[next++];
            }
        }
    }
}

} // namespace tabengine
