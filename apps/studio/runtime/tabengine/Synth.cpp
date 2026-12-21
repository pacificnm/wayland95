#include "tabengine/Synth.h"

#include <algorithm>
#include <array>
#include <filesystem>

#include <fluidsynth.h>

namespace tabengine {

namespace {
constexpr int kMaxChannels = 256; // FluidSynth's most
}

std::shared_ptr<Synth> Synth::make(const std::string &soundFont, const Song &song, double sampleRate)
{
    // What it has to say goes to our own errors, not the terminal.
    static const bool quiet = [] {
        for (int level = FLUID_PANIC; level < LAST_LOG_LEVEL; ++level)
            fluid_set_log_function(level, nullptr, nullptr);
        return true;
    }();
    (void)quiet;
    if (soundFont.empty() || !fluid_is_soundfont(soundFont.c_str()))
        return nullptr;

    std::shared_ptr<Synth> s(new Synth);
    // Channel 0 is for single notes; then a channel for each a track uses.
    struct Setup
    {
        int program = 0;
        bool drums = false;
    };
    std::vector<Setup> setups{{25, false}};
    s->m_channels.assign(song.tracks.size(), std::vector<int>(16, -1));
    for (std::size_t t = 0; t < song.tracks.size(); ++t) {
        const Track &track = song.tracks[t];
        for (const Event &e : track.events) {
            int &to = s->m_channels[t][std::size_t(e.channel())];
            if (to >= 0)
                continue;
            if (int(setups.size()) < kMaxChannels) {
                to = int(setups.size());
                setups.push_back({std::clamp(track.program, 0, 127), track.drums});
            } else { // (more than 255 strings in a song: they share)
                to = 1 + int((t * 16 + std::size_t(e.channel())) % (kMaxChannels - 1));
            }
        }
    }

    s->m_settings = new_fluid_settings();
    if (!s->m_settings)
        return nullptr;
    fluid_settings_setnum(s->m_settings, "synth.sample-rate", sampleRate);
    fluid_settings_setint(s->m_settings, "synth.midi-channels", (int(setups.size()) + 15) / 16 * 16);
    fluid_settings_setint(s->m_settings, "synth.dynamic-sample-loading", 1); // only the instruments the song has
    fluid_settings_setint(s->m_settings, "synth.polyphony", 256);
    fluid_settings_setnum(s->m_settings, "synth.gain", 0.5);
    fluid_settings_setint(s->m_settings, "synth.chorus.active", 0);
    s->m_synth = new_fluid_synth(s->m_settings);
    if (!s->m_synth)
        return nullptr;
    const int font = fluid_synth_sfload(s->m_synth, soundFont.c_str(), 0);
    if (font == FLUID_FAILED)
        return nullptr;
    for (int c = 0; c < int(setups.size()); ++c) {
        const Setup &setup = setups[std::size_t(c)];
        fluid_synth_set_channel_type(s->m_synth, c, setup.drums ? CHANNEL_TYPE_DRUM : CHANNEL_TYPE_MELODIC);
        if (setup.drums) {
            if (fluid_synth_program_select(s->m_synth, c, font, 128, setup.program) != FLUID_OK)
                fluid_synth_program_select(s->m_synth, c, font, 128, 0); // the standard kit
        } else if (fluid_synth_program_select(s->m_synth, c, font, 0, setup.program) != FLUID_OK) {
            fluid_synth_program_change(s->m_synth, c, setup.program); // the nearest it has
        }
        fluid_synth_pitch_wheel_sens(s->m_synth, c, 2);
    }
    return s;
}

Synth::~Synth()
{
    if (m_synth)
        delete_fluid_synth(m_synth);
    if (m_settings)
        delete_fluid_settings(m_settings);
}

int Synth::channel(int track, int midiChannel) const noexcept
{
    if (track < 0 || track >= int(m_channels.size()) || midiChannel < 0 || midiChannel > 15)
        return -1;
    return m_channels[std::size_t(track)][std::size_t(midiChannel)];
}

void Synth::noteOn(int channel, int key, int velocity) noexcept
{
    if (channel >= 0 && key >= 0 && key < 128)
        fluid_synth_noteon(m_synth, channel, key, std::clamp(velocity, 1, 127));
}

void Synth::noteOff(int channel, int key) noexcept
{
    if (channel >= 0 && key >= 0 && key < 128)
        fluid_synth_noteoff(m_synth, channel, key);
}

void Synth::bend(int channel, int value) noexcept
{
    if (channel >= 0)
        fluid_synth_pitch_bend(m_synth, channel, std::clamp(value, 0, 16383));
}

void Synth::controller(int channel, int number, int value) noexcept
{
    if (channel >= 0)
        fluid_synth_cc(m_synth, channel, number, std::clamp(value, 0, 127));
}

void Synth::silence() noexcept { fluid_synth_all_sounds_off(m_synth, -1); }

void Synth::render(float *stereo, int frames) noexcept
{
    fluid_synth_write_float(m_synth, frames, stereo, 0, 2, stereo, 1, 2);
}

std::string defaultSoundFont()
{
    for (const char *path : {"/usr/share/sounds/sf2/FluidR3_GM.sf2", "/usr/share/sounds/sf3/FluidR3_GM.sf3", "/usr/share/sounds/sf2/TimGM6mb.sf2",
                             "/usr/share/sounds/sf3/default-GM.sf3", "/usr/share/sounds/sf2/default-GM.sf2"}) {
        std::error_code none;
        if (std::filesystem::is_regular_file(path, none))
            return path;
    }
    return {};
}

} // namespace tabengine
