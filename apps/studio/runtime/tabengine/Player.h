#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "tabengine/Song.h"
#include "tabengine/Synth.h"

// Plays a Song through a Synth, each event on its exact sample: speed, loop,
// count-in, metronome, transpose, and each track's volume, mute and solo, all
// of them while it plays. Stopping, jumping and muting end every note they
// should, so nothing hangs. Without a synth it keeps time in silence.
//
// The audio thread calls render(); any other thread the rest. What's behind
// the lock is short (a synth is made elsewhere and handed over). No Qt.
namespace tabengine {

class Player
{
public:
    explicit Player(double sampleRate = 48000.0);
    double sampleRate() const noexcept { return m_rate; }

    // A song (nullptr: none), stopped at its start, every track at 100, no loop.
    void setSong(std::shared_ptr<const Song> song);
    void setSynth(std::shared_ptr<Synth> synth); // made for that song

    void play(bool countIn);
    void pause();
    void seek(Tick tick); // while it plays too
    void setSpeed(double speed);        // 0.25..2
    void setTranspose(int semitones);   // not drums
    void setVolume(double volume);      // 0..1, of all of it
    void setMetronome(bool on, double volume);
    void setLoop(Tick from, Tick to);   // to <= from: none
    void setTrack(int track, double volume, bool mute, bool solo);
    void playNote(int key, double seconds); // by itself, song or not; several make a chord

    struct State
    {
        Tick tick = 0;
        bool playing = false;  // or counting in
        bool counting = false;
        bool finished = false; // played to its end
        int loops = 0;         // times round the loop since play()
    };
    State state() const;       // as rendered so far
    // As it was at an earlier frame of what render() has made: what's being heard.
    State stateAt(std::int64_t frame) const;
    std::int64_t frames() const; // rendered in all
    // Whether anything can still be heard (notes die away after a stop).
    bool silent() const;

    void render(float *stereo, int frames); // interleaved

private:
    struct Note
    {
        int channel, written, sounding; // the key as written, and as transposed
    };
    struct TrackState
    {
        std::size_t next = 0;
        double volume = 1.0;
        bool mute = false, solo = false, audible = true;
        std::vector<Note> notes;
        std::array<bool, 16> touched{}; // bends or controllers to put back
    };
    struct Click
    {
        double phase = 0, step = 0, level = 0;
        int left = 0, length = 0;
    };

    void flush(int track);
    void flushAll();
    void jump(Tick tick);
    void mix();
    void sendVolume(int track);
    void fire(int track, const Event &event);
    void click(bool strong, double level);
    Tick beatAfter(double tick, bool orAt) const;
    int framesTo(Tick tick, double ticksPerFrame) const;
    void renderSound(float *out, int frames);
    void record();

    const double m_rate;
    mutable std::mutex m_lock;
    std::shared_ptr<const Song> m_song;
    std::shared_ptr<Synth> m_synth;
    std::vector<TrackState> m_tracks;
    double m_at = 0; // ticks
    State m_state;
    double m_speed = 1.0, m_volume = 0.8, m_heardVolume = 0.8, m_metronomeVolume = 0.6;
    int m_transpose = 0;
    bool m_metronome = false;
    Tick m_loopFrom = 0, m_loopTo = 0;
    Tick m_nextBeat = 0;
    int m_countLeft = 0;       // beats of the count-in still to click
    double m_countFrames = 0;  // frames to the next one
    int m_countBeats = 0;
    std::array<Click, 4> m_clicks{};
    int m_nextClick = 0;
    struct Preview
    {
        int key = 0;
        std::int64_t left = 0; // frames
    };
    std::vector<Preview> m_previews; // single notes sounding
    std::int64_t m_frames = 0;
    std::int64_t m_quietFrames = 1 << 30;
    struct Past
    {
        std::int64_t frame = 0;
        State state;
    };
    std::array<Past, 512> m_past{}; // a ring: a record a render() or so
    std::size_t m_pastNext = 0;
};

} // namespace tabengine
