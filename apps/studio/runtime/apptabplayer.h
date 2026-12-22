#pragma once

#include "tabengine/Player.h"
#include "tabengine/TabFile.h"
#include "tabengine/TabLayout.h"

#include <QQuickPaintedItem>
#include <QThreadPool>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

class TabAudio;

// What a TabPlayer element shows: a tab file, read on a worker thread by
// tabengine and laid out as tab, notation or both. It is as big as the
// element and paints only the systems in view, from scrollX, scrollY. The
// cursor is a place this works out (cursorRect, barRects); the element
// (AppTabPlayer.qml) draws it over the tab, so moving it repaints nothing.
//
// It plays the song too: its Player (tabengine) makes the sound, TabAudio puts
// it out, and a timer here moves the cursor to what's being heard. In a test
// run there's no sound and no clock: advance() is both.
//
// Bars count from 1 here and in code; tabengine's count from 0. Places in the
// content are in pixels as shown (zoomed).
class TabPlayerView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    // the file
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap info READ info NOTIFY stateChanged)
    Q_PROPERTY(QVariantList trackList READ trackList NOTIFY stateChanged)
    Q_PROPERTY(QVariantList sections READ sections NOTIFY stateChanged)
    Q_PROPERTY(int barCount READ barCount NOTIFY stateChanged)
    Q_PROPERTY(qreal duration READ duration NOTIFY speedChanged)
    // what's shown of it
    Q_PROPERTY(QVariantList tracks READ tracks WRITE setTracks NOTIFY tracksChanged)
    Q_PROPERTY(QString viewMode READ viewMode WRITE setViewMode NOTIFY lookChanged)
    Q_PROPERTY(bool horizontal READ horizontal WRITE setHorizontal NOTIFY lookChanged)
    Q_PROPERTY(int zoom READ zoom WRITE setZoom NOTIFY lookChanged)
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY lookChanged)
    Q_PROPERTY(bool chordDiagrams READ chordDiagrams WRITE setChordDiagrams NOTIFY lookChanged)
    Q_PROPERTY(bool lyrics READ lyrics WRITE setLyrics NOTIFY lookChanged)
    Q_PROPERTY(bool sample READ sample WRITE setSample NOTIFY lookChanged) // a few bars of its own (the form designer)
    Q_PROPERTY(QColor paper READ paper NOTIFY lookChanged)
    // where
    Q_PROPERTY(qreal scrollX READ scrollX WRITE setScrollX NOTIFY scrollChanged)
    Q_PROPERTY(qreal scrollY READ scrollY WRITE setScrollY NOTIFY scrollChanged)
    Q_PROPERTY(qreal contentWidth READ contentWidth NOTIFY layoutChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY layoutChanged)
    Q_PROPERTY(QVariantMap position READ position NOTIFY cursorChanged)
    Q_PROPERTY(qreal tempo READ tempo NOTIFY cursorChanged)
    Q_PROPERTY(QRectF cursorRect READ cursorRect NOTIFY cursorChanged)
    Q_PROPERTY(QRectF cursorBarRect READ cursorBarRect NOTIFY cursorChanged)
    // playing
    Q_PROPERTY(bool testing READ testing WRITE setTesting NOTIFY soundChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(int speed READ speed WRITE setSpeed NOTIFY speedChanged)
    Q_PROPERTY(int transpose READ transpose WRITE setTranspose NOTIFY soundChanged)
    Q_PROPERTY(bool transposeNotation READ transposeNotation WRITE setTransposeNotation NOTIFY lookChanged)
    Q_PROPERTY(bool countIn MEMBER m_countIn NOTIFY soundChanged)
    Q_PROPERTY(bool metronome READ metronome WRITE setMetronome NOTIFY soundChanged)
    Q_PROPERTY(int metronomeVolume READ metronomeVolume WRITE setMetronomeVolume NOTIFY soundChanged)
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY soundChanged)
    Q_PROPERTY(bool autoSwitch MEMBER m_autoSwitch NOTIFY soundChanged)
    Q_PROPERTY(QString soundFont READ soundFont WRITE setSoundFont NOTIFY soundChanged)
    Q_PROPERTY(QString soundFontName READ soundFontName NOTIFY soundFontChanged)
    Q_PROPERTY(QString soundFontError READ soundFontError NOTIFY soundFontChanged)
    Q_PROPERTY(QVariant loop READ loop NOTIFY loopChanged)
    Q_PROPERTY(bool looping READ looping WRITE setLooping NOTIFY loopChanged)
    Q_PROPERTY(int loopCount READ loopCount NOTIFY loopPassed)
    Q_PROPERTY(QVariantList mix READ mix NOTIFY mixChanged)
    Q_PROPERTY(QVariant selection READ selection NOTIFY selectionChanged)

public:
    explicit TabPlayerView(QQuickItem *parent = nullptr);
    ~TabPlayerView() override;

    bool loading() const { return m_loading; }
    bool ready() const { return m_file && !m_sample; }
    QString error() const { return m_error; }
    QVariantMap info() const { return m_info; }
    QVariantList trackList() const { return m_trackList; }
    QVariantList sections() const { return m_sections; }
    int barCount() const;
    qreal duration() const;
    QVariantList tracks() const;
    void setTracks(const QVariantList &tracks);
    QString viewMode() const { return m_viewMode; }
    void setViewMode(const QString &mode);
    bool horizontal() const { return m_horizontal; }
    void setHorizontal(bool on);
    int zoom() const { return m_zoom; }
    void setZoom(int percent);
    bool dark() const { return m_dark; }
    void setDark(bool on);
    bool chordDiagrams() const { return m_diagrams; }
    void setChordDiagrams(bool on);
    bool lyrics() const { return m_lyrics; }
    void setLyrics(bool on);
    bool sample() const { return m_sample; }
    void setSample(bool on);
    QColor paper() const;
    qreal scrollX() const { return m_scrollX; }
    void setScrollX(qreal x);
    qreal scrollY() const { return m_scrollY; }
    void setScrollY(qreal y);
    qreal contentWidth() const;
    qreal contentHeight() const;
    QVariantMap position() const;
    qreal tempo() const;
    QRectF cursorRect() const;
    QRectF cursorBarRect() const;
    QVariant selection() const;

    bool testing() const { return m_testing; }
    void setTesting(bool on);
    bool playing() const { return m_playing; }
    int speed() const { return m_speed; }
    void setSpeed(int percent);
    int transpose() const { return m_transpose; }
    void setTranspose(int semitones);
    bool transposeNotation() const { return m_transposeNotation; }
    void setTransposeNotation(bool on);
    bool metronome() const { return m_metronome; }
    void setMetronome(bool on);
    int metronomeVolume() const { return m_metronomeVolume; }
    void setMetronomeVolume(int volume);
    int volume() const { return m_volume; }
    void setVolume(int volume);
    QString soundFont() const { return m_soundFont; }
    void setSoundFont(const QString &path);
    QString soundFontName() const { return m_soundFontName; }
    QString soundFontError() const { return m_soundFontError; }
    QVariant loop() const;
    bool looping() const { return m_looping; }
    void setLooping(bool on);
    int loopCount() const { return m_loopCount; }
    QVariantList mix() const;

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop(); // to the loop's start, or the beginning
    Q_INVOKABLE bool toStart();
    Q_INVOKABLE void setLoop(int from, int to);
    Q_INVOKABLE void clearLoop();
    Q_INVOKABLE void setTrackVolume(int track, int volume);
    Q_INVOKABLE void setTrackMute(int track, bool on);
    Q_INVOKABLE void setTrackSolo(int track, bool on);
    Q_INVOKABLE void resetMix();
    Q_INVOKABLE void playNote(int key, int ms);
    // (a test run's: this much time goes by)
    Q_INVOKABLE void advance(int ms);

    // Onto paper and into files, on a worker thread, with what isn't said in the
    // options as it's shown and set here. Each gives a number at once, and
    // exportDone with it later (exportProgress on the way).
    Q_INVOKABLE int printPdf(const QString &path, const QVariantMap &options); // tracks, viewMode, chords, paper, landscape, zoom, from, to
    Q_INVOKABLE int exportMidi(const QString &path, const QVariantMap &options); // tracks, onlyPlaying, speed, transpose
    Q_INVOKABLE int renderAudio(const QString &path, const QVariantMap &options); // speed, transpose, mix, volume, sampleRate
    Q_INVOKABLE bool cancelExports(); // false: there are none

    // Reads a file ("": none): then loaded() or failed().
    Q_INVOKABLE void load(const QString &path);
    // The cursor: each says whether there was somewhere to go.
    Q_INVOKABLE bool seekBar(int bar);
    Q_INVOKABLE bool seekMs(qreal ms);
    Q_INVOKABLE bool seekPoint(qreal x, qreal y); // the beat nearest a point of the content
    Q_INVOKABLE bool moveBeats(int by);
    Q_INVOKABLE bool moveLines(int by);
    Q_INVOKABLE int barAtPoint(qreal x, qreal y); // 0: none
    Q_INVOKABLE void select(int from, int to);    // 0, 0: nothing
    // The scroll that shows the whole system the cursor is in.
    Q_INVOKABLE QPointF scrollForCursor();

    void paint(QPainter *painter) override;

signals:
    void stateChanged();
    void tracksChanged();
    void lookChanged();
    void scrollChanged();
    void layoutChanged();
    void cursorChanged();
    void selectionChanged();
    void loaded();
    void failed();
    void moved();                      // the cursor went somewhere else
    void speedChanged();
    void soundChanged();
    void soundFontChanged();
    void soundFontLoaded();
    void playingChanged();
    void started();
    void paused();
    void stopped();
    void finished();
    void loopChanged();
    void loopPassed();
    void mixChanged();
    void trackSwitched();
    void playFailed(const QString &why);
    void exportProgress(int id, double fraction);
    void exportDone(int id, const QVariantMap &result);
    void laidOut(QPointF scroll);      // drawn anew; the scroll that keeps the same music in view

protected:
    void geometryChange(const QRectF &now, const QRectF &before) override;

private:
    const tabengine::Score *score() const { return m_file && m_file->score ? &*m_file->score : nullptr; }
    void clear();
    using Work = std::function<QVariantMap(const QString &part, const std::atomic_bool &cancel, const std::function<void(double)> &progress)>;
    int exporting(const QString &path, Work work, const QString &problem = QString());
    std::vector<int> tracksIn(const QVariantMap &options, const std::vector<int> &otherwise) const;
    tabengine::SheetView sheetView(const QString &mode) const;
    void relayoutSoon();
    void relayout();
    void flush();
    void placeCursor();
    bool goTo(tabengine::Tick tick);
    int playIndex() const; // the played bar the cursor is in, -1: none
    int playIndexOf(int bar) const;
    tabengine::Tick barTicks(int bar) const;
    double scale() const { return m_zoom / 100.0; }
    void follow();                     // the cursor to where the music is
    bool halt();                       // no more playing, the cursor where it was heard; false: it had just ended
    void applyLoop();
    void applyTrack(int track);
    void loadSynth();
    bool listen();                     // the sound output on; false: there's none
    void switchTrack();
    tabengine::Tick startTick() const;
    const tabengine::Score &drawn() const { return m_transposed ? *m_transposed : *score(); }
    QRectF shown(double x, double y, double w, double h) const;

    QThreadPool m_reader;
    int m_generation = 0;
    std::shared_ptr<const tabengine::TabFileResult> m_file;
    bool m_loading = false;
    QString m_error, m_path;
    QVariantMap m_info;
    QVariantList m_trackList, m_sections;
    std::vector<int> m_tracks;
    QString m_viewMode = QStringLiteral("Tab");
    bool m_horizontal = false, m_dark = false, m_diagrams = true, m_lyrics = true, m_sample = false;
    int m_zoom = 100;
    qreal m_scrollX = 0, m_scrollY = 0;
    tabengine::TabLayoutResult m_layout;
    bool m_dirty = false;
    int m_layoutZoom = 100; // what m_layout was made for
    tabengine::Tick m_tick = 0;
    tabengine::TabCursor m_cursor;
    int m_selectFrom = -1, m_selectTo = -1; // from 0

    struct Channel
    {
        int volume = 100;
        bool mute = false, solo = false;
    };
    tabengine::Player m_player;
    std::unique_ptr<TabAudio> m_audio;
    QThreadPool m_synths;
    QThreadPool m_exports;
    int m_nextExport = 0;
    std::map<int, std::shared_ptr<std::atomic_bool>> m_cancels; // of those going on
    QTimer m_clock;
    std::shared_ptr<const tabengine::Score> m_transposed; // as drawn, with transposeNotation
    int m_transposedBy = 0;
    bool m_testing = false, m_playing = false, m_countIn = false, m_metronome = false, m_autoSwitch = false, m_transposeNotation = false;
    int m_speed = 100, m_transpose = 0, m_metronomeVolume = 60, m_volume = 80;
    QString m_soundFont, m_soundFontName, m_soundFontError;
    int m_synthGeneration = 0;
    bool m_synthLoading = false, m_synthReady = false, m_playWaits = false;
    std::vector<std::pair<int, int>> m_notesWaiting;
    int m_loopFrom = -1, m_loopTo = -1; // bars, from 0
    bool m_looping = false;
    int m_loopCount = 0;
    std::vector<Channel> m_mix;
    qint64 m_asked = 0;  // the Player's frame when it was last told something: nothing before it counts
    qint64 m_told = 0;   // when `moved` was last sent, ms
    int m_lastPlayed = -1;
};
