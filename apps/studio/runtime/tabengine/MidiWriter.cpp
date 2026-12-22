#include "tabengine/MidiWriter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace tabengine {

namespace {

using Bytes = std::vector<std::uint8_t>;

void be(Bytes &out, std::uint32_t v, int bytes)
{
    for (int i = bytes - 1; i >= 0; --i)
        out.push_back(std::uint8_t(v >> (8 * i)));
}

// One MTrk chunk: events are given in tick order.
class TrackWriter
{
public:
    void meta(Tick tick, int type, const Bytes &data)
    {
        delta(tick);
        m_data.push_back(0xFF);
        m_data.push_back(std::uint8_t(type));
        vlq(std::uint32_t(data.size()));
        m_data.insert(m_data.end(), data.begin(), data.end());
    }
    void text(Tick tick, int type, const std::string &s)
    {
        if (!s.empty())
            meta(tick, type, Bytes(s.begin(), s.end()));
    }
    void message(Tick tick, int status, int d1, int d2 = -1)
    {
        delta(tick);
        m_data.push_back(std::uint8_t(status));
        m_data.push_back(std::uint8_t(d1 & 0x7F));
        if (d2 >= 0)
            m_data.push_back(std::uint8_t(d2 & 0x7F));
    }
    void finish(Bytes &out, Tick end)
    {
        meta(std::max(end, m_at), 0x2F, {});
        be(out, 0x4D54726B, 4); // "MTrk"
        be(out, std::uint32_t(m_data.size()), 4);
        out.insert(out.end(), m_data.begin(), m_data.end());
    }

private:
    void delta(Tick tick)
    {
        vlq(std::uint32_t(std::clamp<Tick>(tick - m_at, 0, 0x0FFFFFFF)));
        m_at = std::max(m_at, tick);
    }
    void vlq(std::uint32_t v)
    {
        for (int shift = 21; shift > 0; shift -= 7)
            if (v >> shift)
                m_data.push_back(std::uint8_t(0x80 | ((v >> shift) & 0x7F)));
        m_data.push_back(std::uint8_t(v & 0x7F));
    }
    Bytes m_data;
    Tick m_at = 0;
};

// The file's channel for each of a track's (-1: it has nothing on it).
using ChannelMap = std::array<int, 16>;

std::vector<ChannelMap> shareChannels(const Song &song, const MidiWriteOptions &options)
{
    std::vector<ChannelMap> maps(options.tracks.size());
    std::vector<int> free;
    for (int c = 0; c < 16; ++c)
        if (c != kDrumChannel)
            free.push_back(c);
    const std::size_t melodic = std::size_t(std::count_if(options.tracks.begin(), options.tracks.end(), [&](const auto &t) {
        return !song.tracks[std::size_t(t.track)].drums;
    }));

    // Each track's own; when there are more than 15, those with the same instrument share.
    std::size_t next = 0;
    std::map<int, int> byProgram;
    std::vector<std::vector<int>> strings(maps.size()); // still to be given one, the most wanting first
    for (std::size_t i = 0; i < maps.size(); ++i) {
        const Track &track = song.tracks[std::size_t(options.tracks[i].track)];
        maps[i].fill(-1);
        std::array<bool, 16> used{}, bends{};
        for (const Event &e : track.events) {
            used[std::size_t(e.channel())] = true;
            if (e.type() == 0xE0)
                bends[std::size_t(e.channel())] = true;
        }
        int own = kDrumChannel;
        if (!track.drums) {
            const auto shared = melodic > free.size() ? byProgram.find(track.program) : byProgram.end();
            if (shared != byProgram.end()) {
                own = shared->second;
            } else {
                own = free[next++ % free.size()];
                byProgram.emplace(track.program, own);
            }
        }
        for (int c = 0; c < 16; ++c)
            if (used[std::size_t(c)])
                maps[i][std::size_t(c)] = own;
        if (track.drums)
            continue;
        for (const bool bent : {true, false})
            for (int c = 0; c < 16; ++c)
                if (used[std::size_t(c)] && bends[std::size_t(c)] == bent)
                    strings[i].push_back(c);
        if (!strings[i].empty())
            strings[i].pop_back(); // (one string keeps the track's own)
    }
    // A string a track in turn, bending ones before any that don't.
    const auto bendsOn = [&](std::size_t i, int c) {
        const auto &events = song.tracks[std::size_t(options.tracks[i].track)].events;
        return std::any_of(events.begin(), events.end(), [&](const Event &e) { return e.type() == 0xE0 && e.channel() == c; });
    };
    for (const bool bent : {true, false})
        for (bool given = true; given && next < free.size();) {
            given = false;
            for (std::size_t i = 0; i < maps.size() && next < free.size(); ++i)
                if (!strings[i].empty() && (!bent || bendsOn(i, strings[i].front()))) {
                    maps[i][std::size_t(strings[i].front())] = free[next++];
                    strings[i].erase(strings[i].begin());
                    given = true;
                }
        }
    return maps;
}

} // namespace

std::vector<std::uint8_t> writeMidiFile(const Song &song, const MidiWriteOptions &wanted)
{
    MidiWriteOptions options = wanted;
    std::erase_if(options.tracks, [&](const auto &t) { return t.track < 0 || t.track >= int(song.tracks.size()); });
    const double speed = std::clamp(options.speed, 0.1, 10.0);

    Bytes out;
    be(out, 0x4D546864, 4); // "MThd"
    be(out, 6, 4);
    be(out, 1, 2);
    be(out, std::uint32_t(options.tracks.size() + 1), 2);
    be(out, std::uint32_t(std::clamp(song.tempo.ppq(), 1, 32767)), 2);

    // The conductor track, its three lists put in order.
    struct Mark
    {
        Tick tick;
        int type;
        Bytes data;
    };
    std::vector<Mark> marks;
    for (const TimeSignature &t : song.tempo.timeSignatures()) {
        int power = 0;
        while ((1 << power) < t.denominator && power < 7)
            ++power;
        marks.push_back({t.tick, 0x58, {std::uint8_t(std::clamp(t.numerator, 1, 255)), std::uint8_t(power), 24, 8}});
    }
    for (const TempoChange &t : song.tempo.tempos()) {
        Bytes data;
        be(data, std::uint32_t(std::clamp(std::round(60000000.0 / (t.bpm * speed)), 1.0, 16777215.0)), 3);
        marks.push_back({t.tick, 0x51, std::move(data)});
    }
    for (const auto &[tick, text] : options.markers)
        marks.push_back({tick, 0x06, Bytes(text.begin(), text.end())});
    std::stable_sort(marks.begin(), marks.end(), [](const Mark &a, const Mark &b) { return a.tick < b.tick; });
    TrackWriter conductor;
    conductor.text(0, 0x03, options.title);
    for (const Mark &m : marks)
        conductor.meta(m.tick, m.type, m.data);
    conductor.finish(out, song.length);

    const std::vector<ChannelMap> maps = shareChannels(song, options);
    for (std::size_t i = 0; i < options.tracks.size(); ++i) {
        const Track &track = song.tracks[std::size_t(options.tracks[i].track)];
        const ChannelMap &map = maps[i];
        TrackWriter w;
        w.text(0, 0x03, track.name);
        w.text(0, 0x04, track.instrument);
        std::array<bool, 16> set{};
        for (const int c : map) {
            if (c < 0 || set[std::size_t(c)])
                continue;
            set[std::size_t(c)] = true;
            w.message(0, 0xC0 | c, std::clamp(track.program, 0, 127));
            // (a controller's effect is its square; 100 is what a file with none is played at)
            w.message(0, 0xB0 | c, 7, int(std::lround(100.0 * std::sqrt(std::clamp(options.tracks[i].volume, 0.0, 1.0)))));
            if (c != kDrumChannel) { // bends are of 2 semitones at the most
                w.message(0, 0xB0 | c, 101, 0);
                w.message(0, 0xB0 | c, 100, 0);
                w.message(0, 0xB0 | c, 6, 2);
                w.message(0, 0xB0 | c, 38, 0);
            }
        }
        // Whose each note sounding is: (channel, key) -> the string that holds it, and since when.
        struct Holder
        {
            int string = 0;
            Tick since = 0;
        };
        std::map<std::pair<int, int>, Holder> sounding;
        for (const Event &e : track.events) {
            const int c = map[std::size_t(e.channel())];
            if (c < 0)
                continue;
            const int key = e.data1 + (track.drums ? 0 : options.transpose);
            const std::pair<int, int> note{c, key};
            const auto held = sounding.find(note);
            switch (e.type()) {
            case 0x90:
                if (key < 0 || key > 127)
                    break;
                if (held != sounding.end()) {
                    if (held->second.since == e.tick && held->second.string != e.channel())
                        break; // the same note, on another string
                    w.message(e.tick, 0x80 | c, key, 0);
                }
                w.message(e.tick, 0x90 | c, key, std::max<int>(1, e.data2));
                sounding[note] = {e.channel(), e.tick};
                break;
            case 0x80:
                if (held == sounding.end() || held->second.string != e.channel())
                    break;
                w.message(e.tick, 0x80 | c, key, 0);
                sounding.erase(held);
                break;
            case 0xB0:
            case 0xE0:
                w.message(e.tick, e.type() | c, e.data1, e.data2);
                break;
            default:
                break;
            }
        }
        for (const auto &[note, holder] : sounding)
            w.message(song.length, 0x80 | note.first, note.second, 0);
        w.finish(out, song.length);
    }
    return out;
}

} // namespace tabengine
