#include <QtTest>

#include <cmath>
#include <vector>

#include "tabengine/Player.h"
#include "tabengine/TabFile.h"

using namespace tabengine;

namespace {

constexpr double kRate = 48000.0;

// Four bars of 4/4 at 120: a bar is two seconds. A note a beat on track 0, a drum on each on track 1.
std::shared_ptr<Song> makeSong()
{
    auto s = std::make_shared<Song>();
    s->tempo = TempoMap(480);
    s->tempo.addTimeSignature(0, 4, 4);
    s->tempo.addTempo(0, 120.0);
    Track guitar, drums;
    guitar.program = 25;
    drums.drums = true;
    for (int b = 0; b < 16; ++b) {
        const Tick at = b * 480;
        guitar.events.push_back({at, 0x90, 60, 100});
        guitar.events.push_back({at + 400, 0x80, 60, 0});
        drums.events.push_back({at, 0x99, 36, 100});
        drums.events.push_back({at + 200, 0x89, 36, 0});
    }
    s->length = 16 * 480;
    finishTrack(guitar, s->length);
    finishTrack(drums, s->length);
    s->tracks = {guitar, drums};
    return s;
}

std::vector<float> run(Player &p, double seconds)
{
    std::vector<float> out(std::size_t(seconds * kRate) * 2);
    for (std::size_t at = 0; at < out.size(); at += 960) // in pieces, as a device asks
        p.render(out.data() + at, int(std::min<std::size_t>(960, out.size() - at) / 2));
    return out;
}

double loudness(const std::vector<float> &v, double from, double to)
{
    double sum = 0;
    const std::size_t a = std::size_t(from * kRate) * 2, b = std::min(v.size(), std::size_t(to * kRate) * 2);
    for (std::size_t i = a; i < b; ++i)
        sum += double(v[i]) * v[i];
    return std::sqrt(sum / double(std::max<std::size_t>(1, b - a)));
}

bool near(Tick a, Tick b) { return std::abs(a - b) <= 2; }

} // namespace

class TestPlayer : public QObject
{
    Q_OBJECT

private slots:
    void keepsTime()
    {
        Player p(kRate);
        p.setSong(makeSong());
        run(p, 0.5);
        QCOMPARE(p.state().tick, Tick(0)); // not until it's asked
        p.play(false);
        run(p, 1.0);
        QVERIFY(near(p.state().tick, 960));
        p.setSpeed(0.5);
        run(p, 1.0);
        QVERIFY(near(p.state().tick, 1440));
        p.pause();
        run(p, 1.0);
        QVERIFY(near(p.state().tick, 1440));
        p.play(false);
        p.setSpeed(2.0);
        run(p, 0.5);
        QVERIFY(near(p.state().tick, 2400));
        p.seek(480);
        QCOMPARE(p.state().tick, Tick(480));
        QVERIFY(p.state().playing);
    }

    void tempoChanges()
    {
        auto s = makeSong();
        s->tempo.addTempo(960, 60.0);
        Player p(kRate);
        p.setSong(s);
        p.play(false);
        run(p, 2.0); // a second at 120, a second at 60
        QVERIFY(near(p.state().tick, 960 + 480));
        QVERIFY(std::abs(s->tempo.secondsAt(p.state().tick) - 2.0) < 0.01);
    }

    void finishes()
    {
        Player p(kRate);
        p.setSong(makeSong());
        p.seek(15 * 480);
        p.play(false);
        run(p, 1.0);
        QVERIFY(p.state().finished && !p.state().playing);
        QCOMPARE(p.state().tick, Tick(16 * 480));
        p.play(false); // again: from the beginning
        run(p, 0.5);
        QVERIFY(near(p.state().tick, 480));
        QVERIFY(!p.state().finished);
    }

    void loops()
    {
        Player p(kRate);
        p.setSong(makeSong());
        p.setLoop(1920, 3840); // bar 2: two seconds
        p.play(false);         // outside it: from its start
        QCOMPARE(p.state().tick, Tick(1920));
        run(p, 5.0);
        QCOMPARE(p.state().loops, 2);
        QVERIFY(near(p.state().tick, 1920 + 960));
        p.setLoop(5760, 7680); // moved: it goes there
        QCOMPARE(p.state().tick, Tick(5760));
        run(p, 2.5); // the last bar: its end is the song's
        QCOMPARE(p.state().loops, 3);
        QVERIFY(!p.state().finished);
        p.setLoop(0, 0);
        run(p, 3.0);
        QVERIFY(p.state().finished);
    }

    void countsIn()
    {
        Player p(kRate);
        p.setSong(makeSong());
        p.play(true);
        const auto in = run(p, 1.9);
        QVERIFY(p.state().playing && p.state().counting);
        QCOMPARE(p.state().tick, Tick(0));
        for (int b = 0; b < 4; ++b) { // four clicks, half a second apart
            QVERIFY(loudness(in, b * 0.5, b * 0.5 + 0.02) > 0.02);
            if (b < 3)
                QVERIFY(loudness(in, b * 0.5 + 0.1, b * 0.5 + 0.45) < 1e-6);
        }
        run(p, 0.6);
        QVERIFY(!p.state().counting);
        QVERIFY(near(p.state().tick, 480));
    }

    void metronome()
    {
        auto s = makeSong();
        s->tracks.clear();
        Player p(kRate);
        p.setSong(s);
        p.setMetronome(true, 1.0);
        p.play(false);
        const auto on = run(p, 2.0);
        for (int b = 0; b < 4; ++b) {
            QVERIFY(loudness(on, b * 0.5, b * 0.5 + 0.02) > 0.02);
            QVERIFY(loudness(on, b * 0.5 + 0.1, b * 0.5 + 0.45) < 1e-6);
        }
        p.setMetronome(false, 1.0);
        run(p, 0.1);
        QVERIFY(loudness(run(p, 1.0), 0, 1) < 1e-6);
    }

    void whatWasHeard()
    {
        Player p(kRate);
        p.setSong(makeSong());
        p.play(false);
        run(p, 1.0);
        const auto then = p.frames();
        run(p, 0.5);
        QVERIFY(std::abs(p.stateAt(then).tick - 960) < 20);
        QVERIFY(near(p.stateAt(p.frames()).tick, 1440));
        p.seek(0);
        QCOMPARE(p.stateAt(p.frames()).tick, Tick(0)); // a jump counts at once
    }

    void sound()
    {
        const std::string font = defaultSoundFont();
        if (font.empty())
            QSKIP("no SoundFont is installed");
        auto s = makeSong();
        const auto synth = Synth::make(font, *s, kRate);
        QVERIFY(synth);
        QVERIFY(synth->channel(0, 0) > 0 && synth->channel(1, 9) > 0 && synth->channel(0, 5) == -1);
        Player p(kRate);
        p.setSong(s);
        p.setSynth(synth);
        p.play(false);
        const double both = loudness(run(p, 1.0), 0, 1);
        QVERIFY2(both > 0.005, qPrintable(QString::number(both)));
        p.setTrack(1, 1.0, false, true); // only the drums
        const double drums = loudness(run(p, 1.0), 0.5, 1);
        QVERIFY(drums > 0.0005 && drums < both);
        p.setTrack(1, 1.0, true, false);
        p.setTrack(0, 1.0, true, false); // neither
        run(p, 2.0);
        QVERIFY(loudness(run(p, 1.0), 0, 1) < 0.001);
        // Stopped, the notes die away.
        p.setTrack(0, 1.0, false, false);
        p.seek(0);
        run(p, 0.2);
        QVERIFY(!p.silent());
        p.pause();
        run(p, 6.0);
        QVERIFY(p.silent());
        p.playNote(69, 0.5);
        QVERIFY(loudness(run(p, 0.4), 0.1, 0.4) > 0.002);
        // A file that isn't one.
        QVERIFY(!Synth::make(std::string(FIXTURES) + "/riff.gp5", *s, kRate));
        QVERIFY(!Synth::make("/not/there.sf2", *s, kRate));
    }

    void transposed()
    {
        const std::string font = defaultSoundFont();
        if (font.empty())
            QSKIP("no SoundFont is installed");
        // How much of middle C there is: none of it an octave up.
        const auto middleC = [&](int by) {
            auto s = makeSong();
            s->tracks.resize(1);
            Player p(kRate);
            p.setSong(s);
            p.setSynth(Synth::make(font, *s, kRate));
            p.setTranspose(by);
            p.play(false);
            const auto v = run(p, 0.35);
            double re = 0, im = 0, all = 1e-9;
            for (std::size_t i = std::size_t(0.05 * kRate); i < v.size() / 2; ++i) {
                re += v[i * 2] * std::cos(2 * M_PI * 261.63 * double(i) / kRate);
                im += v[i * 2] * std::sin(2 * M_PI * 261.63 * double(i) / kRate);
                all += std::abs(v[i * 2]);
            }
            return std::hypot(re, im) / all;
        };
        const double was = middleC(0), up = middleC(12);
        QVERIFY2(was > 0.1 && up < was / 10, qPrintable(QStringLiteral("%1 %2").arg(was).arg(up)));
    }

    void fixturesPlayThrough()
    {
        for (const char *name : {"/riff.gp3", "/riff.gp5", "/riff.gpx", "/riff.gp", "/riff.musicxml", "/piano.xml"}) {
            const TabFileResult r = readTabFile(std::string(FIXTURES) + name);
            QVERIFY2(r.song, name);
            Player p(kRate);
            auto song = std::make_shared<Song>(*r.song);
            const double length = song->tempo.secondsAt(song->length);
            p.setSong(song);
            p.setSynth(Synth::make(defaultSoundFont(), *song, kRate));
            p.setMetronome(true, 0.5);
            p.play(true);
            run(p, length + 8.0);
            QVERIFY2(p.state().finished, name);
        }
    }

    void nothingLoaded()
    {
        Player p(kRate);
        p.play(true);
        p.seek(50);
        p.setLoop(5, 10);
        p.setTrack(3, 1.0, true, true);
        p.playNote(60, 1.0);
        QVERIFY(loudness(run(p, 0.2), 0, 0.2) < 1e-6);
        QVERIFY(!p.state().playing);
    }
};

QTEST_GUILESS_MAIN(TestPlayer)
#include "tst_player.moc"
