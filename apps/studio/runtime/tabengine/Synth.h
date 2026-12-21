#pragma once

#include <memory>
#include <string>
#include <vector>

#include "tabengine/Song.h"

struct _fluid_hashtable_t;
struct _fluid_synth_t;

// A General MIDI synthesizer (FluidSynth) set up for one song: each of a
// track's MIDI channels (a string of a guitar) gets a channel of its own with
// the track's instrument. No Qt.
namespace tabengine {

class Synth
{
public:
    // Reads a SoundFont (.sf2, .sf3): it can take a while, so not on the audio
    // thread or a window's. nullptr if it can't be read.
    static std::shared_ptr<Synth> make(const std::string &soundFont, const Song &song, double sampleRate);
    ~Synth();
    Synth(const Synth &) = delete;
    Synth &operator=(const Synth &) = delete;

    // The synth's channel for a track's MIDI channel, -1 = none.
    int channel(int track, int midiChannel) const noexcept;
    int previewChannel() const noexcept { return 0; } // for single notes (a guitar)

    void noteOn(int channel, int key, int velocity) noexcept;
    void noteOff(int channel, int key) noexcept;
    void bend(int channel, int value) noexcept; // 0..16383, 8192 = none
    void controller(int channel, int number, int value) noexcept;
    void silence() noexcept; // everything, now
    void render(float *stereo, int frames) noexcept; // interleaved, over what's there

private:
    Synth() = default;
    _fluid_hashtable_t *m_settings = nullptr;
    _fluid_synth_t *m_synth = nullptr;
    std::vector<std::vector<int>> m_channels; // per track, 16
};

// The SoundFont to use when none is chosen: FluidR3_GM, else TimGM6mb, else
// the system's default one; "" when there's none.
std::string defaultSoundFont();

} // namespace tabengine
