#pragma once

#include "wavfile.h"

#include <QColor>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QtQmlIntegration/qqmlintegration.h>

class AudioRecorder;

// What a Waveform element draws: a WAV's envelope (its peaks file, worked
// out once, off the main thread) or a Recorder's as it grows, left channel
// above the middle and right below, from viewStart for viewLength ms (0:
// all of it). The markers, playhead and selection are the element's own
// (AppWaveform.qml), over it.
class WaveformView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString file READ file WRITE setFile NOTIFY fileChanged)
    Q_PROPERTY(QObject *recorder READ recorder WRITE setRecorder NOTIFY recorderChanged)
    Q_PROPERTY(qreal viewStart READ viewStart WRITE setViewStart NOTIFY viewChanged)
    Q_PROPERTY(qreal viewLength READ viewLength WRITE setViewLength NOTIFY viewChanged)
    // the timeline at least this long (ms): a side's expected length, drawn into as it records
    Q_PROPERTY(qreal length READ length WRITE setLength NOTIFY viewChanged)
    // what's drawn, ms: the sound's, or length if that's longer
    Q_PROPERTY(qreal duration READ duration NOTIFY viewChanged)
    // the sound's own length, ms
    Q_PROPERTY(qreal soundLength READ soundLength NOTIFY viewChanged)
    Q_PROPERTY(qreal shownLength READ shownLength NOTIFY viewChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY lookChanged)
    Q_PROPERTY(QColor backColor READ backColor WRITE setBackColor NOTIFY lookChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY stateChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY stateChanged)
    // drawn from the Recorder (true) or the file
    Q_PROPERTY(bool live READ live NOTIFY viewChanged)

public:
    explicit WaveformView(QQuickItem *parent = nullptr);

    QString file() const { return m_file; }
    void setFile(const QString &f);
    QObject *recorder() const;
    void setRecorder(QObject *r);
    qreal viewStart() const { return m_viewStart; }
    void setViewStart(qreal ms);
    qreal viewLength() const { return m_viewLength; }
    void setViewLength(qreal ms);
    qreal length() const { return m_length; }
    void setLength(qreal ms);
    qreal duration() const { return qMax(soundLength(), m_length); }
    qreal soundLength() const;
    qreal shownLength() const;
    QColor color() const { return m_color; }
    void setColor(const QColor &c);
    QColor backColor() const { return m_back; }
    void setBackColor(const QColor &c);
    bool loading() const { return m_loading; }
    bool ready() const { return m_ready; }
    QString errorString() const { return m_error; }
    bool live() const;

    // where a time is across it, and the other way
    Q_INVOKABLE qreal xAt(qreal ms) const;
    Q_INVOKABLE qreal timeAt(qreal x) const;
    // how loud it is there (0 to 1, the louder channel; or "left", "right")
    Q_INVOKABLE qreal peakAt(qreal ms, const QString &channel = QString()) const;
    // the quietest point within `range` ms either side of a time (to snap a marker to)
    Q_INVOKABLE qreal quietestNear(qreal ms, qreal range = 1000) const;

    void paint(QPainter *painter) override;

signals:
    void fileChanged();
    void recorderChanged();
    void viewChanged();
    void lookChanged();
    void stateChanged();
    void loaded();

private:
    void load();
    const QVector<quint16> &left() const;
    const QVector<quint16> &right() const;
    int perSecond() const { return 100; }

    QString m_file;
    QPointer<AudioRecorder> m_recorder;
    WavPeaks m_peaks;
    qreal m_viewStart = 0, m_viewLength = 0, m_length = 0;
    QColor m_color = QColor(0, 200, 0), m_back = QColor(0, 0, 0);
    bool m_loading = false, m_ready = false;
    QString m_error;
    int m_generation = 0;
};
