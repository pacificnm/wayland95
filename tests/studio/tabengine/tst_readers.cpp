#include <QtTest>

#include <QTemporaryDir>

#include <fstream>
#include <iterator>
#include <random>

#include "tabengine/GpxFile.h"
#include "tabengine/MusicXml.h"
#include "tabengine/TabFile.h"
#include "tabengine/TabInfo.h"

using namespace tabengine;

namespace tabengine {
TabFileResult readTabData(std::span<const std::uint8_t> data, const ReadOptions &options);
}

namespace {

using Bytes = std::vector<std::uint8_t>;

std::string fixture(const char *name) { return std::string(FIXTURES) + "/" + name; }

Bytes bytesOf(const std::string &path)
{
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

// Everything the riff's formats should agree on about a track's notes.
std::string notes(const ScoreTrack &track)
{
    std::string out;
    for (const ScoreBar &bar : track.bars) {
        out += "|";
        for (const auto &voice : bar.voices)
            for (const ScoreBeat &beat : voice) {
                out += " " + std::to_string(beat.start) + "+" + std::to_string(beat.length) + ":";
                for (const ScoreNote &n : beat.notes)
                    out += (track.drums ? "" : std::to_string(n.string) + "/" + std::to_string(n.fret) + "=") + std::to_string(n.pitch) + ",";
            }
    }
    return out;
}

Bytes xml(const std::string &body, const char *attributes = "<clef><sign>G</sign></clef>")
{
    const std::string s = "<?xml version=\"1.0\"?><score-partwise><part-list><score-part id=\"P1\"><part-name>P</part-name></score-part></part-list>"
                          "<part id=\"P1\"><measure number=\"1\"><attributes><divisions>4</divisions>" + std::string(attributes) + "</attributes>"
                          + body + "</measure></part></score-partwise>";
    return {s.begin(), s.end()};
}

} // namespace

class TestReaders : public QObject
{
    Q_OBJECT

private slots:
    void riff_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QString>("format");
        QTest::newRow("gp3") << "riff.gp3" << "GP3";
        QTest::newRow("gp4") << "riff.gp4" << "GP4";
        QTest::newRow("gp5") << "riff.gp5" << "GP5";
        QTest::newRow("gpx") << "riff.gpx" << "GPX";
        QTest::newRow("gp") << "riff.gp" << "GP8";
        QTest::newRow("musicxml") << "riff.musicxml" << "MusicXML";
        QTest::newRow("mxl") << "riff.mxl" << "MusicXML";
    }

    // The same song in every format reads the same.
    void riff()
    {
        QFETCH(QString, file);
        QFETCH(QString, format);
        const TabFileResult r = readTabFile(fixture(qPrintable(file)));
        QVERIFY2(r.score && r.song, r.error.c_str());
        QCOMPARE(QString::fromStdString(r.format), format);
        const Score &s = *r.score;
        QCOMPARE(s.title, std::string("Fixture Riff"));
        QCOMPARE(s.subtitle, std::string("For the tests"));
        QCOMPARE(s.artist, std::string("The Test Tones"));
        QCOMPARE(s.words, std::string("A. Writer"));
        const bool old = format == "GP3" || format == "GP4"; // one name for the words and the music
        QCOMPARE(s.music, std::string(old ? "A. Writer" : "B. Composer"));
        QCOMPARE(s.tabber, std::string("C. Tabber"));
        QCOMPARE(s.copyright, std::string("Public domain"));
        if (format != "MusicXML")
            QCOMPARE(s.album, std::string("Small Files"));

        QCOMPARE(s.bars.size(), std::size_t(4));
        QCOMPARE(s.bars[2].time.numerator, 3);
        QCOMPARE(s.bars[3].time.numerator, 4);
        QCOMPARE(s.bars[0].key, 1);
        QCOMPARE(s.bars[0].section.text, std::string("Intro"));
        QCOMPARE(s.bars[1].section.text, std::string("Verse"));
        QVERIFY(s.bars[2].section.empty());
        QCOMPARE(s.playOrder, (std::vector<int>{0, 1, 2, 1, 2, 3}));
        QCOMPARE(s.tempos.size(), std::size_t(2));
        QCOMPARE(s.tempos[0].bpm, 96.0);
        QCOMPARE(s.tempos[1].bar, 3);
        QCOMPARE(s.tempos[1].bpm, 120.0);
        // 18 beats at 96 a minute, then 4 at 120.
        QVERIFY(std::abs(r.song->tempo.secondsAt(r.song->length) - (18 * 60.0 / 96 + 2.0)) < 0.01);

        QCOMPARE(s.tracks.size(), std::size_t(3));
        const ScoreTrack &guitar = s.tracks[0], &bass = s.tracks[1], &drums = s.tracks[2];
        QCOMPARE(guitar.name, std::string("Lead Guitar"));
        QCOMPARE(guitar.tuning, (std::vector<int>{38, 45, 50, 55, 59, 64}));
        QCOMPARE(guitar.program, 29);
        QCOMPARE(bass.tuning, (std::vector<int>{28, 33, 38, 43}));
        QCOMPARE(bass.program, 33);
        QVERIFY(drums.drums && !guitar.drums && !bass.drums);
        QVERIFY(drums.tuning.empty());
        QCOMPARE(instrumentFamily(guitar), std::string("Guitar"));
        QCOMPARE(instrumentFamily(bass), std::string("Bass"));
        QCOMPARE(instrumentFamily(drums), std::string("Drums"));
        QCOMPARE(tuningLabel(guitar.tuning), std::string("Drop D"));
        QCOMPARE(tuningNotes(guitar.tuning), std::string("D A D G B E"));

        QCOMPARE(notes(guitar), std::string("| 0+960:0/0=38,1/0=45,2/0=50, 960+960:2/2=52, 1920+960:2/4=54, 2880+960:"
                                            "| 0+480:0/3=41, 480+480:0/3=41, 960+960:0/5=43, 1920+1920:4/3=62,"
                                            "| 0+1440:5/0=64, 1440+480:5/3=67, 1920+960:5/5=69,"
                                            "| 0+1920:0/0=38, 1920+1920:0/0=38,"));
        QCOMPARE(notes(bass), std::string("| 0+3840:0/0=28,| 0+1920:1/0=33, 1920+1920:1/2=35,| 0+2880:2/0=38,| 0+3840:0/0=28,"));
        QCOMPARE(notes(drums), std::string("| 0+960:36, 960+960:38, 1920+960:36, 2880+960:38,"
                                           "| 0+960:36,42, 960+960:36,42, 1920+960:36,42, 2880+960:36,42,"
                                           "| 0+960:36, 960+960:36, 1920+960:36,| 0+3840:36,49,"));

        const auto technique = [&](int bar, int beat) { return guitar.bars[bar].voices[0][beat].notes[0].techniques; };
        QCOMPARE(technique(0, 1), std::uint32_t(HammerOn));
        QCOMPARE(technique(0, 2), std::uint32_t(HammerTarget));
        QCOMPARE(technique(1, 0), std::uint32_t(format == "GP3" ? 0 : PalmMute)); // GP3 has none
        QCOMPARE(technique(1, 2), std::uint32_t(DeadNote));
        QCOMPARE(technique(1, 3), std::uint32_t(Bend));
        QCOMPARE(guitar.bars[1].voices[0][3].notes[0].bend.back().semitones, 2.0);
        QCOMPARE(technique(2, 0), std::uint32_t(LetRing));
        QCOMPARE(technique(3, 1), std::uint32_t(TieDestination));

        const ScoreBeat &first = guitar.bars[0].voices[0][0];
        QCOMPARE(first.chord, 0);
        QCOMPARE(guitar.chords.at(0).name, std::string("D5"));
        if (format != "GP3") { // (none in GP3)
            QCOMPARE(first.lyrics, std::vector<std::string>{"One"});
            QCOMPARE(guitar.bars[1].voices[0][0].lyrics, std::vector<std::string>{"four"}); // none on the rest
        }
    }

    void headerOnly_data() { riff_data(); }

    // The quick read says the same as the whole one.
    void headerOnly()
    {
        QFETCH(QString, file);
        const TabFileResult whole = readTabFile(fixture(qPrintable(file)));
        const TabFileResult quick = readTabFile(fixture(qPrintable(file)), {true});
        QVERIFY2(quick.score, quick.error.c_str());
        QVERIFY(!quick.song);
        QCOMPARE(quick.format, whole.format);
        QCOMPARE(quick.score->title, whole.score->title);
        QCOMPARE(quick.score->bars.size(), whole.score->bars.size());
        QCOMPARE(quick.score->tempos.at(0).bpm, 96.0);
        QCOMPARE(quick.score->bars[1].section.text, std::string("Verse"));
        for (std::size_t i = 0; i < whole.score->tracks.size(); ++i) {
            const ScoreTrack &a = quick.score->tracks.at(i), &b = whole.score->tracks[i];
            QVERIFY(a.bars.empty());
            QCOMPARE(a.name, b.name);
            QCOMPARE(a.tuning, b.tuning);
            QCOMPARE(a.program, b.program);
            QCOMPARE(a.drums, b.drums);
        }
    }

    void pianoIsKeys()
    {
        const TabFileResult r = readTabFile(fixture("piano.xml"));
        QVERIFY2(r.score, r.error.c_str());
        QCOMPARE(r.score->title, std::string("Fixture Waltz"));
        const ScoreTrack &t = r.score->tracks.at(0);
        QCOMPARE(instrumentFamily(t), std::string("Keys"));
        QVERIFY(t.tuning.empty());
        QCOMPARE(t.bars[0].voices.size(), std::size_t(2)); // a staff each
        QCOMPARE(t.bars[0].voices[1][1].notes.size(), std::size_t(2));
        QCOMPARE(t.bars[0].voices[1][1].notes[1].pitch, 55);
    }

    // The notes on a staff with the same ones on a tab staff under it count once.
    void notationOverTab()
    {
        const std::string pitch = "<pitch><step>E</step><octave>4</octave></pitch>";
        const Bytes f = xml("<note>" + pitch + "<duration>16</duration><voice>1</voice><staff>1</staff><lyric><text>la</text></lyric></note>"
                            "<backup><duration>16</duration></backup>"
                            "<note>" + pitch + "<duration>16</duration><voice>5</voice><staff>2</staff><notations><technical><string>1</string><fret>0</fret>"
                            "</technical></notations></note>",
                            "<staves>2</staves><clef number=\"1\"><sign>G</sign></clef><clef number=\"2\"><sign>TAB</sign></clef>");
        const TabFileResult r = readMusicXml(f);
        QVERIFY2(r.score, r.error.c_str());
        const ScoreTrack &t = r.score->tracks.at(0);
        QCOMPARE(t.tuning, (std::vector<int>{40, 45, 50, 55, 59, 64})); // not said: the usual one
        QCOMPARE(t.bars[0].voices.size(), std::size_t(1));
        const ScoreBeat &b = t.bars[0].voices[0][0];
        QCOMPARE(b.notes.at(0).string, 5);
        QCOMPARE(b.lyrics, std::vector<std::string>{"la"});
        QCOMPARE(r.song->tracks.at(0).noteCount, 1);
    }

    void upbeat()
    {
        const std::string s = "<score-partwise><part id=\"P1\">"
                              "<measure number=\"0\" implicit=\"yes\"><attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time></attributes>"
                              "<note><pitch><step>G</step><octave>4</octave></pitch><duration>1</duration></note></measure>"
                              "<measure number=\"1\"><note><pitch><step>C</step><octave>5</octave></pitch><duration>4</duration></note></measure>"
                              "</part></score-partwise>";
        const TabFileResult r = readMusicXml(Bytes(s.begin(), s.end()));
        QVERIFY2(r.score, r.error.c_str());
        QCOMPARE(r.score->tracks[0].bars[0].voices[0][0].start, Tick(3 * 960));
    }

    void timewise()
    {
        const std::string s = "<score-timewise><part-list><score-part id=\"A\"><part-name>One</part-name></score-part>"
                              "<score-part id=\"B\"><part-name>Two</part-name></score-part></part-list>"
                              "<measure number=\"1\"><part id=\"A\"><note><rest/><duration>4</duration></note></part>"
                              "<part id=\"B\"><note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration></note></part></measure>"
                              "</score-timewise>";
        const TabFileResult r = readMusicXml(Bytes(s.begin(), s.end()));
        QVERIFY2(r.score, r.error.c_str());
        QCOMPARE(r.score->tracks.size(), std::size_t(2));
        QCOMPARE(r.score->tracks[1].name, std::string("Two"));
        QCOMPARE(r.score->tracks[1].bars[0].voices[0][0].notes[0].pitch, 60);
    }

    void families()
    {
        const auto family = [](int program, std::vector<int> tuning = {}) {
            ScoreTrack t;
            t.program = program;
            t.tuning = std::move(tuning);
            return instrumentFamily(t);
        };
        QCOMPARE(family(0), std::string("Keys"));
        QCOMPARE(family(25), std::string("Guitar"));
        QCOMPARE(family(38), std::string("Bass"));
        QCOMPARE(family(48), std::string("Strings"));
        QCOMPARE(family(50, {33, 40, 45, 50, 55, 59, 64}), std::string("Keys")); // a synth, on a seven-string staff
        QCOMPARE(family(127, {40, 45, 50, 55, 59, 64}), std::string("Other"));
    }

    // What isn't a tab file is refused with a reason, whatever its name.
    void notTabs()
    {
        QTemporaryDir dir;
        const auto write = [&](const char *name, const std::string &content) {
            const std::string path = dir.filePath(name).toStdString();
            std::ofstream(path, std::ios::binary) << content;
            return path;
        };
        const std::string paths[] = {write("text.gp", "just some words\n"), write("empty.gp5", ""), write("page.xml", "<html><body/></html>"),
                                     write("cut.gp5", "\x18" "FICHIER GUITAR PRO v5.10"), dir.path().toStdString(), dir.filePath("none.gp").toStdString()};
        for (const std::string &p : paths) {
            const TabFileResult r = readTabFile(p);
            QVERIFY2(!r.score && !r.song, p.c_str());
            QVERIFY2(!r.error.empty(), p.c_str());
        }
    }

    // A wrong ending on the name doesn't matter.
    void byContent()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("song.gp");
        QVERIFY(QFile::copy(QString::fromStdString(fixture("riff.gp4")), path));
        QCOMPARE(readTabFile(path.toStdString()).format, std::string("GP4"));
    }

    void damaged_data() { riff_data(); }

    // Files cut short or with bytes changed: refused, or read somehow, never a crash.
    void damaged()
    {
        QFETCH(QString, file);
        const Bytes good = bytesOf(fixture(qPrintable(file)));
        QVERIFY(!good.empty());
        std::mt19937 random(95);
        const int rounds = qEnvironmentVariableIntValue("TABENGINE_FUZZ") > 0 ? qEnvironmentVariableIntValue("TABENGINE_FUZZ") : 300;
        for (int i = 0; i < rounds; ++i) {
            Bytes bad = good;
            if (i % 4 == 0)
                bad.resize(random() % bad.size());
            else
                for (unsigned n = 1 + random() % 8; n > 0; --n)
                    bad[random() % bad.size()] = i % 2 ? std::uint8_t(random()) : std::uint8_t(random() % 2 ? 0xFF : 0x7F);
            for (const bool header : {false, true}) {
                const TabFileResult r = readTabData(bad, {header});
                QVERIFY(r.score || !r.error.empty());
            }
        }
        // The XML itself, with other numbers in it (and other bytes): inside the packing for GPX.
        if (file != "riff.gpx" && file != "riff.musicxml")
            return;
        const auto inner = file == "riff.gpx" ? unpackBcfz(good) : std::optional(good);
        QVERIFY(inner);
        std::vector<std::size_t> digits;
        for (std::size_t i = 0; i < inner->size(); ++i)
            if (std::isdigit((*inner)[i]))
                digits.push_back(i);
        for (int i = 0; i < rounds; ++i) {
            Bytes bad = *inner;
            for (unsigned n = 1 + random() % 12; n > 0; --n)
                bad[digits[random() % digits.size()]] = std::uint8_t("0123456789-"[random() % 11]);
            if (i % 3 == 0) // a much bigger one
                bad.insert(bad.begin() + std::ptrdiff_t(digits[random() % digits.size()]), 1 + random() % 12, std::uint8_t('9'));
            if (i % 5 == 0)
                bad[random() % bad.size()] = std::uint8_t(random());
            readTabData(bad, {});
        }
    }
};

QTEST_GUILESS_MAIN(TestReaders)
#include "tst_readers.moc"
