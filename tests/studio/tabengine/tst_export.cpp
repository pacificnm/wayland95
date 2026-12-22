#include <QtTest>

#include <cmath>
#include <map>
#include <set>
#include <vector>

#include "tabengine/ChordSheet.h"
#include "tabengine/MidiFile.h"
#include "tabengine/MidiWriter.h"
#include "tabengine/Pitch.h"
#include "tabengine/TabFile.h"

using namespace tabengine;

namespace {

MidiWriteOptions allOf(const Song &song)
{
    MidiWriteOptions o;
    for (int t = 0; t < int(song.tracks.size()); ++t)
        o.tracks.push_back({t, 1.0});
    return o;
}

// Each note as (start, key, length), whatever channel it's on.
std::multiset<std::tuple<Tick, int, Tick>> notes(const Track &t)
{
    std::multiset<std::tuple<Tick, int, Tick>> out;
    std::map<std::pair<int, int>, Tick> on;
    for (const Event &e : t.events) {
        const std::pair<int, int> k{e.channel(), e.data1};
        if (e.type() == 0x90)
            on[k] = e.tick;
        else if (e.type() == 0x80 && on.count(k)) {
            out.insert({on[k], e.data1, e.tick - on[k]});
            on.erase(k);
        }
    }
    return out;
}

std::vector<float> tone(double hz, double rate, int n, bool rich = false)
{
    std::vector<float> v(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        const double p = 2 * M_PI * hz * i / rate;
        v[std::size_t(i)] = float(0.2 * std::sin(p) + (rich ? 0.3 * std::sin(2 * p + 1) + 0.2 * std::sin(3 * p + 2) + 0.1 * std::sin(5 * p) : 0.0));
    }
    return v;
}

// A track that sings: a beat a syllable.
Score sung(const std::vector<std::vector<std::pair<std::string, int>>> &bars, std::vector<std::string> chords)
{
    Score s;
    ScoreTrack t;
    for (const std::string &c : chords)
        t.chords.push_back({c, 1, {0, 2, 2, 0, 0, 0}});
    for (std::size_t m = 0; m < bars.size(); ++m) {
        MasterBar bar;
        s.bars.push_back(bar);
        s.playOrder.push_back(int(m));
        s.playStarts.push_back(Tick(m) * 4 * s.ppq);
        std::vector<ScoreBeat> voice;
        for (std::size_t i = 0; i < bars[m].size(); ++i) {
            ScoreBeat b;
            b.start = Tick(i) * s.ppq;
            b.length = s.ppq;
            if (!bars[m][i].first.empty())
                b.lyrics = {bars[m][i].first};
            b.chord = bars[m][i].second;
            voice.push_back(b);
        }
        t.bars.push_back({{voice}});
    }
    s.tracks.push_back(t);
    return s;
}

std::string written(const SheetLine &l)
{
    if (!l.heading.empty())
        return "# " + l.heading;
    std::string out;
    for (const SheetWords &p : l.parts)
        out += (p.bar ? "|" : "") + (p.chord.empty() ? "" : "[" + p.chord + "]") + p.text;
    return out;
}

} // namespace

class TestExport : public QObject
{
    Q_OBJECT
private slots:
    // Written and read back: the same notes, tempos and time signatures
    void midiRoundTrip_data()
    {
        QTest::addColumn<QString>("file");
        for (const char *f : {"riff.gp", "riff.gp5", "riff.gpx", "riff.musicxml", "piano.xml"})
            QTest::newRow(f) << QString(FIXTURES "/") + f;
    }
    void midiRoundTrip()
    {
        QFETCH(QString, file);
        const TabFileResult read = readTabFile(file.toStdString());
        QVERIFY(read.song);
        const Song &song = *read.song;
        MidiWriteOptions options = allOf(song);
        options.title = "A song";
        const auto data = writeMidiFile(song, options);
        QCOMPARE(std::string(data.begin(), data.begin() + 4), std::string("MThd"));
        const MidiFileResult back = readMidiFile(std::span<const std::uint8_t>(data));
        QVERIFY2(back.song, back.error.c_str());
        QCOMPARE(back.song->title, std::string("A song"));
        QCOMPARE(back.song->length, song.length);
        std::size_t k = 0;
        for (const Track &t : song.tracks) {
            if (t.noteCount == 0)
                continue;
            QVERIFY(k < back.song->tracks.size());
            const Track &b = back.song->tracks[k++];
            QCOMPARE(b.name, t.name);
            QCOMPARE(b.drums, t.drums);
            QCOMPARE(b.program, std::max(0, t.program));
            QCOMPARE(b.noteCount, t.noteCount);
            QVERIFY(notes(b) == notes(t));
        }
        QCOMPARE(back.song->tempo.tempos().size(), song.tempo.tempos().size());
        for (std::size_t i = 0; i < song.tempo.tempos().size(); ++i) {
            QCOMPARE(back.song->tempo.tempos()[i].tick, song.tempo.tempos()[i].tick);
            QVERIFY(std::abs(back.song->tempo.tempos()[i].bpm - song.tempo.tempos()[i].bpm) < 0.01);
        }
        QCOMPARE(back.song->tempo.timeSignatures().size(), song.tempo.timeSignatures().size());
    }
    void midiOptions()
    {
        const TabFileResult read = readTabFile(FIXTURES "/riff.gp");
        MidiWriteOptions options = allOf(*read.song);
        options.tracks.resize(1);
        options.tracks.push_back({99, 1.0}); // (there's none)
        options.speed = 0.5;
        options.transpose = 2;
        const MidiFileResult back = readMidiFile(std::span<const std::uint8_t>(writeMidiFile(*read.song, options)));
        QVERIFY(back.song);
        QCOMPARE(int(back.song->tracks.size()), 1);
        QCOMPARE(back.song->tracks[0].lowestNote, read.song->tracks[0].lowestNote + 2);
        QVERIFY(std::abs(back.song->tempo.tempos()[0].bpm * 2 - read.song->tempo.tempos()[0].bpm) < 0.01);
    }
    // More strings than channels: no two instruments on one, drums alone on 10, bends by themselves
    void midiChannels()
    {
        Song song;
        song.length = 4800;
        for (int t = 0; t < 6; ++t) {
            Track track;
            track.name = std::to_string(t);
            track.program = 24 + t;
            for (int s = 0; s < 6; ++s) {
                const int c = t == 5 ? kDrumChannel : s;
                if (t == 0 && s == 3)
                    track.events.push_back({Tick(s) * 100, std::uint8_t(0xE0 | c), 0, 80});
                track.events.push_back({Tick(s) * 100, std::uint8_t(0x90 | c), std::uint8_t(40 + s), 90});
                track.events.push_back({Tick(s) * 100 + 100, std::uint8_t(0x80 | c), std::uint8_t(40 + s), 0});
            }
            finishTrack(track, song.length);
            song.tracks.push_back(track);
        }
        const MidiFileResult back = readMidiFile(std::span<const std::uint8_t>(writeMidiFile(song, allOf(song))));
        QVERIFY(back.song);
        QCOMPARE(int(back.song->tracks.size()), 6);
        std::map<int, int> owner;
        for (int t = 0; t < 6; ++t) {
            const Track &track = back.song->tracks[std::size_t(t)];
            QCOMPARE(track.noteCount, 6);
            QCOMPARE(track.program, 24 + t);
            int bent = -1;
            std::map<int, int> count;
            for (const Event &e : track.events) {
                if (e.type() == 0xE0)
                    bent = e.channel();
                if (e.type() != 0x90)
                    continue;
                ++count[e.channel()];
                QVERIFY(owner.emplace(e.channel(), t).first->second == t);
                QCOMPARE(e.channel() == kDrumChannel, t == 5);
            }
            if (t == 0) {
                QVERIFY(bent >= 0);
                QCOMPARE(count[bent], 1);
            }
        }
    }
    // The same note on two strings that share a channel is one note
    void midiUnison()
    {
        Song song;
        song.length = 1000;
        for (int t = 0; t < 15; ++t) { // (no channels to spare)
            Track track;
            track.program = t;
            track.events = {{0, 0x90, 64, 90}, {0, 0x91, 64, 90}, {200, 0x80, 64, 0}, {300, 0x81, 64, 0}, {400, 0x91, 64, 90}, {500, 0x81, 64, 0}};
            finishTrack(track, song.length);
            song.tracks.push_back(track);
        }
        const MidiFileResult back = readMidiFile(std::span<const std::uint8_t>(writeMidiFile(song, allOf(song))));
        QVERIFY(back.song);
        const std::multiset<std::tuple<Tick, int, Tick>> want{{0, 64, 200}, {400, 64, 100}};
        QVERIFY(notes(back.song->tracks[3]) == want);
    }

    void pitch_data()
    {
        QTest::addColumn<double>("hz");
        for (const double hz : {30.87, 41.2, 55.0, 82.41, 110.0, 113.0, 146.83, 196.0, 246.94, 329.63, 440.0, 659.26, 987.77, 1318.5})
            QTest::newRow(qPrintable(QString::number(hz))) << hz;
    }
    void pitch()
    {
        QFETCH(double, hz);
        PitchFinder finder(44100.0);
        for (const bool rich : {false, true}) { // (with harmonics louder than the note itself: still its octave)
            const Pitch p = finder.find(tone(hz, 44100.0, finder.window(), rich).data());
            const double cents = 1200.0 * std::log2(std::max(1.0, p.frequency) / hz);
            QVERIFY2(std::abs(cents) < 1.0, qPrintable(QString("%1 Hz, %2 cents").arg(p.frequency).arg(cents)));
            QVERIFY(p.confidence > 0.95);
        }
    }
    void noPitch()
    {
        PitchFinder finder(44100.0);
        std::vector<float> v(std::size_t(finder.window()), 0.0f);
        QCOMPARE(finder.find(v.data()).frequency, 0.0);
        QCOMPARE(finder.find(v.data()).confidence, 0.0);
        std::srand(1);
        for (float &x : v)
            x = float(std::rand()) / float(RAND_MAX) - 0.5f;
        QCOMPARE(finder.find(v.data()).frequency, 0.0);
        QVERIFY(finder.find(v.data()).confidence < 0.6);
    }
    void noteNames()
    {
        QCOMPARE(noteName(61), std::string("C#"));
        QCOMPARE(octaveOf(60), 4);
        QCOMPARE(octaveOf(40), 2);
        QCOMPARE(octaveOf(59), 3);
        QVERIFY(std::abs(midiOf(442.0, 442.0) - 69.0) < 1e-9);
        QVERIFY(std::abs(frequencyOf(40) - 82.41) < 0.01);
    }

    void words()
    {
        Score s = sung({{{"O-", 0}, {"ver", -1}, {"the", 1}, {"hills", -1}}, {{"we", -1}, {"went", -1}, {"a-", 0}, {"way", -1}},
                        {{"Down", 1}, {"to", -1}, {"the", -1}, {"sea", 1}}, {{"", 0}, {"", -1}, {"", 1}, {"", -1}}}, {"Em", "G"});
        s.bars[0].section = {"A", "Verse"};
        const ChordSheet sheet = chordSheet(s, {0});
        QVERIFY(!sheet.empty);
        QCOMPARE(int(sheet.chords.size()), 2);
        std::vector<std::string> lines;
        for (const SheetLine &l : sheet.lines)
            lines.push_back(written(l));
        const std::vector<std::string> want{"# A  Verse", "[Em]Over [G]the hills we went [Em]away ", "[G]Down to the sea ", "|[Em][G]"};
        for (std::size_t i = 0; i < std::max(lines.size(), want.size()); ++i)
            QCOMPARE(i < lines.size() ? lines[i] : "", i < want.size() ? want[i] : "");
    }
    // A repeat: its second verse the second time
    void verses()
    {
        Score s = sung({{{"one", -1}, {"two", -1}}}, {});
        s.tracks[0].bars[0].voices[0][0].lyrics.push_back("three");
        s.tracks[0].bars[0].voices[0][1].lyrics.push_back("four");
        s.playOrder = {0, 0, 0};
        const ChordSheet sheet = chordSheet(s, {0});
        std::string all;
        for (const SheetLine &l : sheet.lines)
            all += written(l);
        QCOMPARE(all, std::string("one two three four three four "));
    }
    void nothingToSing()
    {
        QVERIFY(chordSheet(sung({{{"", -1}}}, {}), {0}).empty);
    }
};

QTEST_GUILESS_MAIN(TestExport)
#include "tst_export.moc"
