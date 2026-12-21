#pragma once

#include "tabengine/TabFile.h"
#include "tabengine/TabLayout.h"

#include <QQuickPaintedItem>
#include <QThreadPool>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>
#include <vector>

// What a TabPlayer element shows: a tab file, read on a worker thread by
// tabengine and laid out as tab, notation or both. It is as big as the
// element and paints only the systems in view, from scrollX, scrollY. The
// cursor is a place this works out (cursorRect, barRects); the element
// (AppTabPlayer.qml) draws it over the tab, so moving it repaints nothing.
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
    Q_PROPERTY(qreal duration READ duration NOTIFY stateChanged)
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
    void laidOut(QPointF scroll);      // drawn anew; the scroll that keeps the same music in view

protected:
    void geometryChange(const QRectF &now, const QRectF &before) override;

private:
    const tabengine::Score *score() const { return m_file && m_file->score ? &*m_file->score : nullptr; }
    void clear();
    void relayoutSoon();
    void relayout();
    void flush();
    void placeCursor();
    bool goTo(tabengine::Tick tick);
    int playIndex() const; // the played bar the cursor is in, -1: none
    int playIndexOf(int bar) const;
    tabengine::Tick barTicks(int bar) const;
    double scale() const { return m_zoom / 100.0; }
    QRectF shown(double x, double y, double w, double h) const;

    QThreadPool m_reader;
    int m_generation = 0;
    std::shared_ptr<const tabengine::TabFileResult> m_file;
    bool m_loading = false;
    QString m_error;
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
};
