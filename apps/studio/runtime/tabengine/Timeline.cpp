#include "tabengine/Timeline.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <vector>

namespace tabengine {

namespace {

constexpr int kMaxRepeat = 16;
constexpr std::size_t kMaxEvents = 4000000;  // per track: likewise
constexpr std::size_t kMaxPlayedBars = 20000; // hours of music: a damaged file's repeats stop here

// Events at the same tick: note-offs first, then bends and controllers, then note-ons.
struct Pending
{
    Event event;
    int order = 0;
};

int channelFor(const ScoreTrack &track, int string)
{
    if (track.drums)
        return kDrumChannel;
    const int c = std::clamp(string, 0, 14);
    return c >= kDrumChannel ? c + 1 : c;
}

std::uint16_t bendValue(double semitones) // for a ±2 semitone range
{
    return std::uint16_t(std::clamp(8192.0 + semitones / 2.0 * 8191.0, 0.0, 16383.0));
}

Track trackEvents(const Score &score, const ScoreTrack &st, Tick songEnd)
{
    Track track;
    track.name = st.name;
    track.instrument = st.instrument;
    track.program = st.program;
    std::vector<Pending> events;

    // A note being held on a string, until its end is known (ties extend it).
    struct Held
    {
        bool active = false;
        int pitch = 0, channel = 0, velocity = 0;
        Tick on = 0, off = 0;
        bool letRing = false;
    };
    std::map<int, Held> held; // voice * 64 + string
    const auto flush = [&](Held &h, Tick nextStart) {
        if (!h.active)
            return;
        const Tick off = h.letRing ? std::max(h.off, nextStart) : h.off;
        events.push_back({{h.on, std::uint8_t(0x90 | h.channel), std::uint8_t(h.pitch), std::uint8_t(h.velocity)}, 2});
        events.push_back({{std::max(off, h.on + 1), std::uint8_t(0x80 | h.channel), std::uint8_t(h.pitch), 0}, 0});
        h.active = false;
    };

    if (st.bars.empty())
        return track;
    for (std::size_t k = 0; k < score.playOrder.size() && events.size() < kMaxEvents; ++k) {
        const ScoreBar &bar = st.bars[std::size_t(score.playOrder[k])];
        const Tick barStart = score.playStarts[k];
        for (std::size_t v = 0; v < bar.voices.size(); ++v) {
            for (const ScoreBeat &beat : bar.voices[v]) {
                const Tick start = barStart + beat.start;
                for (const ScoreNote &note : beat.notes) {
                    Held &h = held[int(v) * 64 + std::clamp(note.string, 0, 63)];
                    const int channel = channelFor(st, note.string);
                    if ((note.techniques & TieDestination) && h.active) {
                        // The note on this string, held on (a tied harmonic isn't marked as one again).
                        h.off = start + beat.length;
                        continue;
                    }
                    flush(h, start);
                    int velocity = note.velocity > 0 ? note.velocity : beat.velocity;
                    if (note.techniques & Accent)
                        velocity += 16;
                    if (note.techniques & (GhostNote | DeadNote))
                        velocity = velocity * 3 / 5;
                    if (note.techniques & HammerTarget) // not picked
                        velocity = velocity * 7 / 8;
                    Tick length = beat.length;
                    if (note.techniques & DeadNote)
                        length = std::min<Tick>(length, score.ppq / 8);
                    else if ((note.techniques & PalmMute) && !st.drums)
                        length = std::max<Tick>(1, std::min<Tick>(length * 3 / 5, score.ppq / 2));
                    h = {true, note.pitch, channel, std::clamp(velocity, 1, 127), start, start + length,
                         (note.techniques & LetRing) != 0};
                    if ((note.techniques & Vibrato) && note.bend.empty() && !st.drums) {
                        // The pitch swings a little, once the note has been held a moment: about five times a second at 120 BPM.
                        const Tick swing = std::max<Tick>(8, score.ppq * 2 / 5), end = start + beat.length;
                        for (Tick t = start + std::min<Tick>(beat.length / 4, score.ppq / 4), n = 0; t < end; t += swing / 8, ++n) {
                            const std::uint16_t value = bendValue(0.25 * std::sin(double(n) * 3.14159265358979 / 4.0));
                            events.push_back({{t, std::uint8_t(0xE0 | channel), std::uint8_t(value & 0x7F), std::uint8_t(value >> 7)}, 1});
                        }
                        const std::uint16_t centre = bendValue(0.0);
                        events.push_back({{end, std::uint8_t(0xE0 | channel), std::uint8_t(centre & 0x7F), std::uint8_t(centre >> 7)}, 1});
                    }
                    if (!note.bend.empty() && !st.drums) {
                        for (const BendPoint &p : note.bend) {
                            const std::uint16_t value = bendValue(p.semitones);
                            events.push_back({{start + Tick(std::llround(p.offset * double(beat.length))),
                                               std::uint8_t(0xE0 | channel), std::uint8_t(value & 0x7F),
                                               std::uint8_t(value >> 7)},
                                              1});
                        }
                        const std::uint16_t centre = bendValue(0.0);
                        events.push_back({{start + beat.length, std::uint8_t(0xE0 | channel), std::uint8_t(centre & 0x7F),
                                           std::uint8_t(centre >> 7)},
                                          1});
                    }
                }
            }
        }
    }
    for (auto &[key, h] : held)
        flush(h, h.off);
    // In time; at the same tick offs, then bends, then ons, each by channel (string), then pitch.
    std::stable_sort(events.begin(), events.end(), [](const Pending &a, const Pending &b) {
        if (a.event.tick != b.event.tick)
            return a.event.tick < b.event.tick;
        if (a.order != b.order)
            return a.order < b.order;
        if (a.event.channel() != b.event.channel())
            return a.event.channel() < b.event.channel();
        return a.event.data1 < b.event.data1;
    });
    track.events.reserve(events.size());
    for (const Pending &p : events)
        track.events.push_back(p.event);
    finishTrack(track, songEnd);
    if (st.drums) // a drum kit is drums even if a file sets it up oddly
        track.drums = true;
    return track;
}

} // namespace

std::vector<int> playOrder(const std::vector<MasterBar> &bars)
{
    std::vector<int> order;
    const int n = int(bars.size());
    int start = 0; // the current repeat section's first bar
    int pass = 1;  // which time through it
    const std::size_t limit = std::min(kMaxPlayedBars, std::size_t(n) * kMaxRepeat + 16);
    for (int i = 0; i < n && order.size() < limit;) {
        const MasterBar &bar = bars[std::size_t(i)];
        if (bar.repeatStart && i != start) {
            start = i;
            pass = 1;
        }
        if (bar.endings != 0 && !(pass <= 32 && (bar.endings & (1u << (pass - 1))))) {
            ++i; // an alternate ending for another pass
            continue;
        }
        order.push_back(i);
        if (bar.repeatEnd) {
            const int count = std::clamp(bar.repeatCount, 2, kMaxRepeat);
            if (pass < count) {
                ++pass;
                i = start;
                continue;
            }
            pass = 1;
            start = i + 1; // a later repeat end without a start goes back to here
        }
        ++i;
    }
    return order;
}

Song buildSong(Score &score)
{
    score.playOrder = playOrder(score.bars);
    score.playStarts.clear();
    Song song;
    song.title = score.title;
    song.tempo = TempoMap(score.ppq);
    // The tempo in force at each bar's start, as written, and where its own marks are.
    std::vector<double> bpmAt(score.bars.size(), 120.0);
    std::vector<std::size_t> firstMark(score.bars.size() + 1, 0);
    double bpm = score.tempos.empty() ? 120.0 : score.tempos.front().bpm;
    std::size_t next = 0;
    for (std::size_t m = 0; m < score.bars.size(); ++m) {
        firstMark[m] = next;
        while (next < score.tempos.size() && score.tempos[next].bar == int(m) && score.tempos[next].position <= 0.0)
            bpm = score.tempos[next++].bpm;
        bpmAt[m] = bpm;
        while (next < score.tempos.size() && score.tempos[next].bar == int(m))
            bpm = score.tempos[next++].bpm;
    }
    firstMark[score.bars.size()] = next;

    Tick played = 0;
    TimeSignature lastTime{-1, 0, 0};
    double lastBpm = -1.0;
    for (const int m : score.playOrder) {
        const MasterBar &bar = score.bars[std::size_t(m)];
        const Tick length = barTicks(score, bar);
        score.playStarts.push_back(played);
        if (bar.time.numerator != lastTime.numerator || bar.time.denominator != lastTime.denominator) {
            song.tempo.addTimeSignature(played, bar.time.numerator, bar.time.denominator);
            lastTime = bar.time;
        }
        if (bpmAt[std::size_t(m)] != lastBpm) {
            lastBpm = bpmAt[std::size_t(m)];
            song.tempo.addTempo(played, lastBpm);
        }
        for (std::size_t i = firstMark[std::size_t(m)]; i < firstMark[std::size_t(m) + 1]; ++i)
            if (const TempoMark &mark = score.tempos[i]; mark.position > 0.0) {
                song.tempo.addTempo(played + Tick(std::llround(mark.position * double(length))), mark.bpm);
                lastBpm = mark.bpm;
            }
        played += length;
    }
    song.length = played;
    for (const ScoreTrack &st : score.tracks) {
        Track track = trackEvents(score, st, played);
        if (track.noteCount > 0) // keep tracks lined up with the score's: empty ones stay, silent
            song.tracks.push_back(std::move(track));
        else
            song.tracks.push_back(Track{st.name, st.instrument, 0, st.program, st.drums, {}, 0, -1, -1});
    }
    return song;
}

void finishTempos(Score &score)
{
    const int last = int(score.bars.size()) - 1;
    for (TempoMark &t : score.tempos) {
        t.bar = std::clamp(t.bar, 0, std::max(0, last));
        t.position = std::clamp(t.position, 0.0, 1.0);
        t.bpm = std::clamp(t.bpm, 1.0, 1000.0);
    }
    std::stable_sort(score.tempos.begin(), score.tempos.end(), [](const TempoMark &a, const TempoMark &b) {
        return a.bar != b.bar ? a.bar < b.bar : a.position < b.position;
    });
}

void spreadEndings(std::vector<MasterBar> &bars)
{
    for (std::size_t i = 0; i < bars.size(); ++i) {
        if (bars[i].endings == 0 || bars[i].repeatEnd)
            continue;
        std::size_t end = i + 1; // the bar that closes this ending, if there is one
        while (end < bars.size() && bars[end].endings == 0 && !bars[end].repeatStart && !bars[end].repeatEnd)
            ++end;
        if (end < bars.size() && bars[end].repeatEnd && bars[end].endings == 0 && !bars[end].repeatStart)
            for (std::size_t k = i + 1; k <= end; ++k)
                bars[k].endings = bars[i].endings;
    }
}

void linkHammerOns(ScoreTrack &track)
{
    std::map<int, bool> waiting; // voice * 64 + string: a hammer-on started there
    for (ScoreBar &bar : track.bars)
        for (std::size_t v = 0; v < bar.voices.size(); ++v)
            for (ScoreBeat &beat : bar.voices[v])
                for (ScoreNote &note : beat.notes) {
                    bool &w = waiting[int(v) * 64 + std::clamp(note.string, 0, 63)];
                    if (w && !(note.techniques & TieDestination))
                        note.techniques |= HammerTarget;
                    w = (note.techniques & HammerOn) != 0;
                }
}

int harmonicInterval(double fret)
{
    if (fret <= 0.0)
        return 0;
    const double x = 1.0 - std::pow(2.0, -fret / 12.0); // where on the string
    for (int n = 2; n <= 8; ++n)
        for (int k = 1; k < n; ++k)
            if (std::gcd(k, n) == 1 && std::abs(x - double(k) / n) < 0.012)
                return int(std::lround(12.0 * std::log2(double(n))));
    return 12;
}

} // namespace tabengine
