#include "appwaveform.h"

#include "apprecorder.h"

#include <QPainter>
#include <QThread>
#include <memory>

WaveformView::WaveformView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(false);
    connect(this, &QQuickItem::widthChanged, this, [this]() { update(); });
    connect(this, &QQuickItem::heightChanged, this, [this]() { update(); });
}

void WaveformView::setFile(const QString &f)
{
    if (f == m_file)
        return;
    m_file = f;
    emit fileChanged();
    load();
}

void WaveformView::load()
{
    const int gen = ++m_generation;
    m_peaks = WavPeaks();
    m_ready = false;
    m_error.clear();
    if (m_file.isEmpty()) {
        m_loading = false;
        emit stateChanged();
        emit viewChanged();
        update();
        return;
    }
    m_loading = true;
    emit stateChanged();
    auto result = std::make_shared<WavPeaks>();
    const QString path = m_file;
    QThread *t = QThread::create([result, path]() { *result = WavPeaks::load(path); });
    connect(t, &QThread::finished, this, [this, t, result, gen]() {
        t->deleteLater();
        if (gen != m_generation)
            return;
        m_peaks = std::move(*result);
        m_loading = false;
        m_error = m_peaks.error;
        m_ready = m_error.isEmpty();
        emit stateChanged();
        emit viewChanged();
        update();
        emit loaded();
    });
    t->start();
}

QObject *WaveformView::recorder() const { return m_recorder; }

void WaveformView::setRecorder(QObject *r)
{
    auto *rec = qobject_cast<AudioRecorder *>(r);
    if (rec == m_recorder)
        return;
    if (m_recorder)
        disconnect(m_recorder, nullptr, this, nullptr);
    m_recorder = rec;
    if (rec) {
        connect(rec, &AudioRecorder::envelopeGrown, this, [this]() {
            emit viewChanged();
            update();
        });
        connect(rec, &AudioRecorder::stateChanged, this, [this]() { emit viewChanged(); });
    }
    emit recorderChanged();
    emit viewChanged();
    update();
}

bool WaveformView::live() const
{
    return m_recorder && (m_recorder->recording() || m_recorder->paused() || !m_recorder->envelopeLeft().isEmpty() || m_file.isEmpty());
}

const QVector<quint16> &WaveformView::left() const { return live() ? m_recorder->envelopeLeft() : m_peaks.left; }
const QVector<quint16> &WaveformView::right() const { return live() ? m_recorder->envelopeRight() : m_peaks.right; }

qreal WaveformView::soundLength() const
{
    if (live())
        return qreal(m_recorder->envelopeLeft().size()) * 1000 / perSecond();
    return m_peaks.durationMs();
}

qreal WaveformView::shownLength() const
{
    const qreal d = duration();
    return m_viewLength > 0 ? qMin(m_viewLength, d > 0 ? d : m_viewLength) : d;
}

void WaveformView::setViewStart(qreal ms)
{
    ms = qMax<qreal>(0, ms);
    if (qFuzzyCompare(ms + 1, m_viewStart + 1))
        return;
    m_viewStart = ms;
    emit viewChanged();
    update();
}

void WaveformView::setViewLength(qreal ms)
{
    ms = qMax<qreal>(0, ms);
    if (qFuzzyCompare(ms + 1, m_viewLength + 1))
        return;
    m_viewLength = ms;
    emit viewChanged();
    update();
}

void WaveformView::setLength(qreal ms)
{
    ms = qMax<qreal>(0, ms);
    if (qFuzzyCompare(ms + 1, m_length + 1))
        return;
    m_length = ms;
    emit viewChanged();
    update();
}

void WaveformView::setColor(const QColor &c)
{
    if (c == m_color)
        return;
    m_color = c;
    emit lookChanged();
    update();
}

void WaveformView::setBackColor(const QColor &c)
{
    if (c == m_back)
        return;
    m_back = c;
    emit lookChanged();
    update();
}

qreal WaveformView::xAt(qreal ms) const
{
    const qreal span = shownLength();
    return span > 0 ? (ms - m_viewStart) * width() / span : 0;
}

qreal WaveformView::timeAt(qreal x) const
{
    const qreal w = width();
    return w > 0 ? qMax<qreal>(0, m_viewStart + x * shownLength() / w) : 0;
}

qreal WaveformView::peakAt(qreal ms, const QString &channel) const
{
    const qsizetype i = qsizetype(ms * perSecond() / 1000);
    const QVector<quint16> &l = left(), &r = right();
    if (i < 0 || i >= l.size())
        return 0;
    if (channel.compare(QLatin1String("left"), Qt::CaseInsensitive) == 0)
        return l.at(i) / 65535.0;
    if (channel.compare(QLatin1String("right"), Qt::CaseInsensitive) == 0)
        return r.value(i) / 65535.0;
    return qMax(l.at(i), r.value(i)) / 65535.0;
}

qreal WaveformView::quietestNear(qreal ms, qreal range) const
{
    const QVector<quint16> &l = left(), &r = right();
    const qsizetype c = qsizetype(ms * perSecond() / 1000);
    const qsizetype a = qMax<qsizetype>(0, c - qsizetype(range * perSecond() / 1000));
    const qsizetype b = qMin<qsizetype>(l.size() - 1, c + qsizetype(range * perSecond() / 1000));
    if (a > b)
        return ms;
    // (the quietest 100 ms, so a single quiet sample in the music doesn't win)
    qsizetype best = c;
    double bestSum = 1e18;
    for (qsizetype i = a; i <= b; ++i) {
        double s = 0;
        for (qsizetype k = qMax<qsizetype>(0, i - 5); k <= qMin<qsizetype>(l.size() - 1, i + 5); ++k)
            s += qMax(l.at(k), r.value(k));
        if (s < bestSum || (s == bestSum && std::abs(i - c) < std::abs(best - c))) {
            bestSum = s;
            best = i;
        }
    }
    return qreal(best) * 1000 / perSecond() + 5;
}

void WaveformView::paint(QPainter *p)
{
    const int w = int(width()), h = int(height());
    p->fillRect(0, 0, w, h, m_back);
    const QVector<quint16> &l = left(), &r = right();
    const qreal span = shownLength();
    const int mid = h / 2;
    QColor axis = m_color;
    axis.setAlphaF(0.45);
    p->setPen(axis);
    p->drawLine(0, mid, w, mid);
    if (l.isEmpty() || span <= 0 || w <= 0)
        return;
    QVector<QLine> lines;
    lines.reserve(w);
    const qreal per = perSecond() / 1000.0;
    for (int x = 0; x < w; ++x) {
        const qreal t0 = m_viewStart + x * span / w, t1 = m_viewStart + (x + 1) * span / w;
        qsizetype i0 = qsizetype(t0 * per), i1 = qMax(i0 + 1, qsizetype(t1 * per));
        if (i0 >= l.size())
            break;
        i1 = qMin(i1, l.size());
        quint16 ml = 0, mr = 0;
        for (qsizetype i = i0; i < i1; ++i) {
            ml = qMax(ml, l.at(i));
            mr = qMax(mr, r.value(i));
        }
        const int up = int(ml / 65535.0 * (mid - 1)), down = int(mr / 65535.0 * (h - mid - 1));
        if (up > 0 || down > 0)
            lines.append(QLine(x, mid - up, x, mid + down));
    }
    p->setPen(m_color);
    p->drawLines(lines);
}
