#include "tabengine/Player.h"

#include <algorithm>
#include <cmath>

namespace tabengine {

namespace {
constexpr int kVolume = 7, kSustain = 64, kModWheel = 1;
constexpr int kBlock = 256; // at most this many frames between looks at the clock
constexpr double kPi = 3.14159265358979323846;
}

Player::Player(double sampleRate) : m_rate(sampleRate) {}

void Player::setSong(std::shared_ptr<const Song> song)
{
    std::shared_ptr<Synth> last; // (made for the last song; freed once the lock is let go)
    const std::lock_guard lock(m_lock);
    last.swap(m_synth);
    m_song = std::move(song);
    m_tracks.assign(m_song ? m_song->tracks.size() : 0, {});
    m_state = {};
    m_loopFrom = m_loopTo = 0;
    m_countLeft = 0;
    m_previews.clear();
    m_at = 0;
    record();
}

void Player::setSynth(std::shared_ptr<Synth> synth)
{
    const std::lock_guard lock(m_lock); // (the last synth goes with the argument, after it)
    if (m_synth)
        flushAll();
    m_synth.swap(synth);
    m_previews.clear();
    mix();
    for (int t = 0; t < int(m_tracks.size()); ++t)
        sendVolume(t);
}

// --- what's asked of it --------------------------------------------------------------

void Player::play(bool countIn)
{
    const std::lock_guard lock(m_lock);
    if (!m_song || m_state.playing)
        return;
    if (m_loopTo > m_loopFrom && (m_at < double(m_loopFrom) || m_at >= double(m_loopTo)))
        jump(m_loopFrom);
    else if (m_at >= double(m_song->length))
        jump(0);
    else
        jump(Tick(m_at));
    m_state.playing = true;
    m_state.finished = false;
    m_state.loops = 0;
    m_countLeft = 0;
    if (countIn) { // a bar of the time it starts in
        m_countBeats = m_countLeft = std::max(1, m_song->tempo.barAt(Tick(m_at)).time.numerator);
        m_countFrames = 0;
        m_state.counting = true;
    }
    record();
}

void Player::pause()
{
    const std::lock_guard lock(m_lock);
    flushAll();
    m_state.playing = m_state.counting = false;
    m_countLeft = 0;
    m_state.tick = Tick(m_at);
    record();
}

void Player::seek(Tick tick)
{
    const std::lock_guard lock(m_lock);
    if (!m_song)
        return;
    flushAll();
    jump(std::clamp<Tick>(tick, 0, m_song->length));
    m_state.finished = false;
    record();
}

void Player::setSpeed(double speed)
{
    const std::lock_guard lock(m_lock);
    m_speed = std::clamp(speed, 0.25, 2.0);
}

void Player::setTranspose(int semitones)
{
    const std::lock_guard lock(m_lock);
    m_transpose = std::clamp(semitones, -12, 12); // (notes that sound now end as they began)
}

void Player::setVolume(double volume)
{
    const std::lock_guard lock(m_lock);
    m_volume = std::clamp(volume, 0.0, 1.0);
    if (m_frames == 0) // (nothing heard yet to be eased from)
        m_heardVolume = m_volume;
}

void Player::setMetronome(bool on, double volume)
{
    const std::lock_guard lock(m_lock);
    if (on && !m_metronome)
        m_nextBeat = beatAfter(m_at, true);
    m_metronome = on;
    m_metronomeVolume = std::clamp(volume, 0.0, 1.0);
}

void Player::setLoop(Tick from, Tick to)
{
    const std::lock_guard lock(m_lock);
    m_loopFrom = from;
    m_loopTo = to > from ? to : from;
    if (m_song && m_state.playing && m_loopTo > m_loopFrom && (m_at < double(m_loopFrom) || m_at >= double(m_loopTo))) {
        flushAll();
        jump(m_loopFrom);
        record();
    }
}

void Player::setTrack(int track, double volume, bool mute, bool solo)
{
    const std::lock_guard lock(m_lock);
    if (track < 0 || track >= int(m_tracks.size()))
        return;
    TrackState &t = m_tracks[std::size_t(track)];
    t.volume = std::clamp(volume, 0.0, 1.0);
    t.mute = mute;
    t.solo = solo;
    sendVolume(track);
    mix();
}

void Player::playNote(int key, double seconds)
{
    const std::lock_guard lock(m_lock);
    if (!m_synth || key < 0 || key > 127)
        return;
    std::erase_if(m_previews, [&](const Preview &p) {
        if (p.key == key)
            m_synth->noteOff(m_synth->previewChannel(), key);
        return p.key == key;
    });
    m_synth->noteOn(m_synth->previewChannel(), key, 100);
    m_previews.push_back({key, std::int64_t(std::clamp(seconds, 0.02, 60.0) * m_rate)});
    m_quietFrames = 0;
}

// --- where it is ------------------------------------------------------------------------

Player::State Player::state() const
{
    const std::lock_guard lock(m_lock);
    return m_state;
}

Player::State Player::stateAt(std::int64_t frame) const
{
    const std::lock_guard lock(m_lock);
    // The latest record at or before it.
    const Past *best = nullptr;
    for (const Past &p : m_past)
        if (p.frame <= frame && (!best || p.frame >= best->frame))
            best = &p;
    // (records of the same frame: the last made counts)
    if (best)
        for (std::size_t back = 1; back <= m_past.size(); ++back) {
            const Past &p = m_past[(m_pastNext + m_past.size() - back) % m_past.size()];
            if (p.frame == best->frame)
                return p.state;
        }
    return m_state;
}

std::int64_t Player::frames() const
{
    const std::lock_guard lock(m_lock);
    return m_frames;
}

bool Player::silent() const
{
    const std::lock_guard lock(m_lock);
    return !m_state.playing && m_previews.empty() && m_quietFrames > std::int64_t(m_rate / 2);
}

void Player::record()
{
    m_past[m_pastNext] = {m_frames, m_state};
    m_pastNext = (m_pastNext + 1) % m_past.size();
}

// --- on the audio thread -------------------------------------------------------------------

void Player::flush(int track)
{
    TrackState &t = m_tracks[std::size_t(track)];
    if (m_synth) {
        for (const Note &n : t.notes)
            m_synth->noteOff(n.channel, n.sounding);
        for (int c = 0; c < 16; ++c)
            if (t.touched[std::size_t(c)]) {
                const int channel = m_synth->channel(track, c);
                m_synth->bend(channel, 8192);
                m_synth->controller(channel, kSustain, 0);
                m_synth->controller(channel, kModWheel, 0);
            }
    }
    t.notes.clear();
    t.touched.fill(false);
}

void Player::flushAll()
{
    for (int t = 0; t < int(m_tracks.size()); ++t)
        flush(t);
}

void Player::jump(Tick tick)
{
    m_at = double(tick);
    m_state.tick = tick;
    for (std::size_t t = 0; t < m_tracks.size(); ++t) {
        const auto &events = m_song->tracks[t].events;
        m_tracks[t].next = std::size_t(
            std::lower_bound(events.begin(), events.end(), tick, [](const Event &e, Tick v) { return e.tick < v; }) - events.begin());
    }
    m_nextBeat = beatAfter(m_at, true);
}

void Player::mix()
{
    const bool solo = std::any_of(m_tracks.begin(), m_tracks.end(), [](const TrackState &t) { return t.solo; });
    for (std::size_t i = 0; i < m_tracks.size(); ++i) {
        TrackState &t = m_tracks[i];
        t.audible = !t.mute && (!solo || t.solo) && t.volume > 0.0;
        if (!t.audible)
            flush(int(i));
    }
}

void Player::sendVolume(int track)
{
    if (!m_synth)
        return;
    for (int c = 0; c < 16; ++c) // (a controller's effect is its square: this makes 50 half as loud a signal)
        m_synth->controller(m_synth->channel(track, c), kVolume, int(std::lround(127.0 * std::sqrt(m_tracks[std::size_t(track)].volume))));
}

void Player::fire(int track, const Event &e)
{
    TrackState &t = m_tracks[std::size_t(track)];
    const int channel = m_synth ? m_synth->channel(track, e.channel()) : -1;
    if (e.type() == 0x80) {
        for (auto n = t.notes.begin(); n != t.notes.end(); ++n)
            if (n->channel == channel && n->written == e.data1) {
                m_synth->noteOff(channel, n->sounding);
                t.notes.erase(n);
                break;
            }
        return;
    }
    if (!t.audible || !m_synth || channel < 0)
        return;
    switch (e.type()) {
    case 0x90: {
        const int key = e.data1 + (m_song->tracks[std::size_t(track)].drums ? 0 : m_transpose);
        if (key < 0 || key > 127 || t.notes.size() >= 128)
            break;
        m_synth->noteOn(channel, key, e.data2);
        t.notes.push_back({channel, e.data1, key});
        break;
    }
    case 0xE0:
        m_synth->bend(channel, e.data1 | (e.data2 << 7));
        t.touched[std::size_t(e.channel())] = true;
        break;
    case 0xB0: // (volume, pan and effects are the mixer's)
        if (e.data1 == kSustain || e.data1 == kModWheel) {
            m_synth->controller(channel, e.data1, e.data2);
            t.touched[std::size_t(e.channel())] = true;
        }
        break;
    default:
        break;
    }
}

void Player::click(bool strong, double level)
{
    Click &c = m_clicks[std::size_t(m_nextClick)];
    m_nextClick = (m_nextClick + 1) % int(m_clicks.size());
    c.phase = 0;
    c.step = 2.0 * kPi * (strong ? 1760.0 : 1175.0) / m_rate;
    c.level = level * (strong ? 0.5 : 0.35);
    c.length = c.left = int(m_rate * 0.04);
}

// The first beat after a tick (or at it).
Tick Player::beatAfter(double tick, bool orAt) const
{
    if (!m_song)
        return 0;
    const Tick from = Tick(std::floor(tick));
    const BarPosition bar = m_song->tempo.barAt(from);
    const Tick length = std::max<Tick>(1, Tick(m_song->tempo.ppq()) * 4 / std::max(1, bar.time.denominator));
    Tick beat = bar.barStart;
    while (double(beat) < tick || (!orAt && double(beat) <= tick))
        beat += length;
    const Tick next = bar.barStart + m_song->tempo.barLength(bar.time); // (a bar may not be a whole number of them)
    return bar.barStart < next && beat > next ? next : beat;
}

int Player::framesTo(Tick tick, double ticksPerFrame) const
{
    return std::max(0, int(std::ceil((double(tick) - m_at) / ticksPerFrame - 1e-6)));
}

void Player::renderSound(float *out, int frames)
{
    if (frames <= 0)
        return;
    if (m_synth) {
        std::erase_if(m_previews, [&](Preview &p) {
            if ((p.left -= frames) > 0)
                return false;
            m_synth->noteOff(m_synth->previewChannel(), p.key);
            return true;
        });
        m_synth->render(out, frames);
    } else {
        std::fill(out, out + frames * 2, 0.0f);
    }
    for (Click &c : m_clicks)
        for (int i = 0; i < frames && c.left > 0; ++i, --c.left) {
            const double fade = double(c.left) / c.length;
            const float v = float(std::sin(c.phase) * c.level * fade * fade);
            c.phase += c.step;
            out[i * 2] += v;
            out[i * 2 + 1] += v;
        }
    float peak = 0;
    for (int i = 0; i < frames; ++i) {
        m_heardVolume += (m_volume - m_heardVolume) * 0.002; // (no step in the sound)
        for (int ch = 0; ch < 2; ++ch) {
            float &v = out[i * 2 + ch];
            v *= float(m_heardVolume);
            if (std::abs(v) > 0.9f) // rounded off, not clipped
                v = std::copysign(0.9f + 0.1f * std::tanh((std::abs(v) - 0.9f) / 0.1f), v);
            peak = std::max(peak, std::abs(v));
        }
    }
    m_quietFrames = peak < 1e-4f ? m_quietFrames + frames : 0;
    m_frames += frames;
}

void Player::render(float *out, int frames)
{
    const std::lock_guard lock(m_lock);
    int noted = 0; // frames since the last record
    while (frames > 0) {
        int run = std::min(frames, kBlock);
        if (!m_state.playing || !m_song) {
            renderSound(out, run);
        } else if (m_state.counting) {
            const TempoMap &tempo = m_song->tempo;
            if (m_countFrames <= 0.0) {
                if (m_countLeft == 0) {
                    m_state.counting = false;
                    continue;
                }
                click(m_countLeft == m_countBeats, std::max(m_metronomeVolume, 0.2));
                --m_countLeft;
                const Tick at = Tick(m_at);
                m_countFrames += m_rate * 60.0 / (tempo.bpmAt(at) * m_speed) * 4.0 / std::max(1, tempo.barAt(at).time.denominator);
            }
            run = std::clamp(int(std::ceil(m_countFrames)), 1, run);
            renderSound(out, run);
            m_countFrames -= run;
        } else {
            // What's due now.
            const bool looping = m_loopTo > m_loopFrom;
            const Tick loopEnd = std::min(m_loopTo, m_song->length);
            const double due = m_at + 1e-6;
            if (looping && due >= double(loopEnd)) {
                flushAll();
                jump(m_loopFrom);
                ++m_state.loops;
                record();
                continue;
            }
            if (due >= double(m_song->length)) {
                flushAll();
                m_at = double(m_song->length);
                m_state.tick = m_song->length;
                m_state.playing = false;
                m_state.finished = true;
                record();
                continue;
            }
            const double ticksPerFrame = m_song->tempo.bpmAt(Tick(due)) * m_speed / 60.0 / m_rate * m_song->tempo.ppq();
            for (std::size_t t = 0; t < m_tracks.size(); ++t) {
                const auto &events = m_song->tracks[t].events;
                std::size_t &next = m_tracks[t].next;
                while (next < events.size() && double(events[next].tick) <= due)
                    fire(int(t), events[next++]);
                if (next < events.size())
                    run = std::min(run, std::max(1, framesTo(events[next].tick, ticksPerFrame)));
            }
            if (m_metronome) {
                if (double(m_nextBeat) <= due) {
                    click(m_song->tempo.barAt(m_nextBeat).barStart == m_nextBeat, m_metronomeVolume);
                    m_nextBeat = beatAfter(due, false);
                }
                run = std::min(run, std::max(1, framesTo(m_nextBeat, ticksPerFrame)));
            }
            const auto &tempos = m_song->tempo.tempos();
            const auto change = std::upper_bound(tempos.begin(), tempos.end(), Tick(due), [](Tick v, const TempoChange &c) { return v < c.tick; });
            if (change != tempos.end())
                run = std::min(run, std::max(1, framesTo(change->tick, ticksPerFrame)));
            run = std::min(run, std::max(1, framesTo(looping ? loopEnd : m_song->length, ticksPerFrame)));
            renderSound(out, run);
            m_at += run * ticksPerFrame;
            m_state.tick = Tick(m_at);
        }
        out += run * 2;
        frames -= run;
        if ((noted += run) >= kBlock || frames <= 0) {
            record();
            noted = 0;
        }
    }
}

} // namespace tabengine
