#include "apptuner.h"

#include "apprecorder.h"

#include <algorithm>
#include <cmath>

using namespace tabengine;

namespace {
constexpr int kHop = 2048;      // samples between looks: about 21 a second
constexpr int kLetGo = 4;       // looks with no clear pitch before the last one is dropped
constexpr double kSure = 0.8;
constexpr double kPi = 3.14159265358979323846;
}

TunerEngine::TunerEngine(QObject *parent) : QObject(parent) { forget(); }

TunerEngine::~TunerEngine()
{
    if (m_input)
        m_input->disconnect(this);
}

void TunerEngine::setDevice(const QString &id)
{
    if (id == m_device)
        return;
    m_device = id;
    emit settingsChanged();
    if (m_listening) { // the other one, from now on
        stop();
        start();
    }
}

void TunerEngine::setA4(double hz)
{
    hz = std::clamp(hz, 430.0, 450.0);
    if (hz == m_a4)
        return;
    m_a4 = hz;
    emit settingsChanged();
    judge();
}

void TunerEngine::setTarget(int midi)
{
    midi = midi < 0 ? -1 : std::min(midi, 127);
    if (midi == m_target)
        return;
    m_target = midi;
    emit settingsChanged();
    judge();
}

void TunerEngine::setSmoothing(int readings)
{
    readings = std::clamp(readings, 0, 10);
    if (readings == m_smoothing)
        return;
    m_smoothing = readings;
    emit settingsChanged();
}

void TunerEngine::setInTuneCents(double cents)
{
    cents = std::clamp(cents, 0.5, 50.0);
    if (cents == m_inTuneCents)
        return;
    m_inTuneCents = cents;
    emit settingsChanged();
    judge();
}

QString TunerEngine::note() const { return m_midi < 0 ? QString() : QString::fromStdString(tabengine::noteName(m_midi)); }

QString TunerEngine::noteName(int midi) const { return QString::fromStdString(tabengine::noteName(midi)) + QString::number(octaveOf(midi)); }

QString TunerEngine::deviceName() const { return m_listening && m_input ? m_input->device() : QString(); }

void TunerEngine::forget()
{
    for (auto &channel : m_sound)
        channel.assign(std::size_t(m_finder.window()), 0.0f);
    m_since = 0;
    m_readings.clear();
    m_unclear = 0;
    m_frequency = m_confidence = m_level = 0;
}

bool TunerEngine::start()
{
    if (m_listening)
        return true;
    forget();
    m_error.clear();
    m_failure.clear();
    if (m_testing && AudioRecorder::testInput().isEmpty()) { // (it hears what the test feeds it)
        m_listening = true;
        emit listeningChanged();
        emit updated();
        return true;
    }
    if (!m_input) {
        m_input = std::make_unique<AudioRecorder>();
        connect(m_input.get(), &AudioRecorder::heard, this, &TunerEngine::hear);
        connect(m_input.get(), &AudioRecorder::failed, this, [this] {
            const QString was = m_input->device();
            m_failure = m_input->failure();
            m_error = m_failure == QLatin1String("unplugged") ? tr("%1 was unplugged.").arg(was)
                    : m_failure == QLatin1String("noSound") ? tr("%1 stopped sending sound.").arg(was) : m_input->errorString();
            const bool on = m_listening;
            m_listening = false;
            forget();
            judge();
            emit listeningChanged();
            if (on) // (else start() says so, once it's done)
                emit failed();
        });
    }
    m_input->setSource(m_device);
    m_input->setSilenceSeconds(1e9);
    if (!m_input->start(QString())) {
        emit failed();
        return false;
    }
    m_listening = true;
    emit listeningChanged();
    emit updated();
    return true;
}

void TunerEngine::stop()
{
    if (!m_listening)
        return;
    m_listening = false;
    if (m_input)
        m_input->stop();
    forget();
    judge();
    emit listeningChanged();
}

void TunerEngine::feed(const QVariantList &samples)
{
    std::vector<float> stereo;
    stereo.reserve(std::size_t(samples.size()) * 2);
    for (const QVariant &v : samples)
        stereo.insert(stereo.end(), 2, v.toFloat());
    hear(stereo.data(), int(samples.size()));
}

void TunerEngine::feedTone(double hz, int ms)
{
    const int frames = int(44.1 * std::clamp(ms, 0, 60000));
    std::vector<float> stereo(std::size_t(frames) * 2);
    for (int i = 0; i < frames; ++i)
        stereo[std::size_t(i) * 2] = stereo[std::size_t(i) * 2 + 1] = float(hz > 0 ? 0.3 * std::sin(2 * kPi * hz * i / 44100.0) : 0.0);
    hear(stereo.data(), frames);
}

void TunerEngine::hear(const float *stereo, int frames)
{
    for (int at = 0; m_listening && at < frames;) {
        const int run = std::min(frames - at, kHop - m_since);
        for (int c = 0; c < 2; ++c) {
            auto &sound = m_sound[c];
            std::move(sound.begin() + run, sound.end(), sound.begin());
            for (int i = 0; i < run; ++i)
                sound[sound.size() - std::size_t(run - i)] = stereo[(at + i) * 2 + c];
        }
        at += run;
        m_since += run;
        if (m_since == kHop) {
            m_since = 0;
            look();
        }
    }
}

void TunerEngine::look()
{
    // The louder channel: an instrument is on one input of an interface, not both.
    double power[2] = { 0, 0 };
    float peak = 0;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = m_sound[c].size() - kHop; i < m_sound[c].size(); ++i) {
            power[c] += double(m_sound[c][i]) * m_sound[c][i];
            peak = std::max(peak, std::abs(m_sound[c][i]));
        }
    m_level = std::clamp((AudioRecorder::toDb(peak) + 60.0) / 60.0, 0.0, 1.0); // (as a Recorder's)
    const Pitch heard = m_finder.find(m_sound[power[1] > power[0] ? 1 : 0].data());
    m_confidence = heard.confidence;
    if (heard.frequency > 0) {
        m_unclear = 0;
        // Another note, not the same one wavering: start again from it.
        if (!m_readings.empty() && std::abs(midiOf(heard.frequency) - midiOf(m_readings.back())) > 0.8)
            m_readings.clear();
        m_readings.push_back(heard.frequency);
        while (int(m_readings.size()) > std::max(1, m_smoothing))
            m_readings.pop_front();
        std::vector<double> sorted(m_readings.begin(), m_readings.end());
        std::sort(sorted.begin(), sorted.end());
        const std::size_t half = sorted.size() / 2;
        m_frequency = sorted.size() % 2 ? sorted[half] : (sorted[half - 1] + sorted[half]) / 2.0;
    } else if (++m_unclear >= kLetGo || heard.confidence == 0) { // (silence lets go at once)
        m_readings.clear();
        m_frequency = 0;
    }
    judge();
    if (heard.frequency > 0 && m_listening)
        emit pitchRead();
}

// What the frequency means, against the target or the nearest note.
void TunerEngine::judge()
{
    const bool was = m_inTune;
    if (m_frequency > 0) {
        const double at = midiOf(m_frequency, m_a4);
        m_midi = m_target >= 0 ? m_target : int(std::lround(at));
        m_cents = std::clamp((at - m_midi) * 100.0, -50.0, 50.0);
        m_inTune = std::abs(at - m_midi) * 100.0 <= m_inTuneCents && (m_confidence >= kSure || (was && m_unclear > 0));
    } else {
        m_midi = m_target;
        m_cents = 0;
        m_inTune = false;
    }
    emit updated();
    if (m_inTune != was)
        emit inTuneTurned();
}
