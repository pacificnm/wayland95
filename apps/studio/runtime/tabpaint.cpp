#include "tabpaint.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

using namespace tabengine;

QFont tabFont()
{
    QFont font(QStringLiteral("Liberation Sans"));
    font.setStyleHint(QFont::SansSerif);
    return font;
}

TabPen::TabPen(QPainter *painter, const TabInk &ink) : m_painter(painter), m_ink(ink), m_font(tabFont()), m_music(QStringLiteral("Noto Music"))
{
    m_music.setStyleHint(QFont::Serif); // clefs, rests, sharps; falls back to any font that has them
}

void TabPen::draw(const TabItem &item)
{
    const QColor color = item.tone == TabItem::Tone::Faint ? m_ink.faint : item.tone == TabItem::Tone::Accent ? m_ink.accent : m_ink.ink;
    switch (item.kind) {
    case TabItem::Kind::Line:
        m_painter->setPen(QPen(color, item.width, Qt::SolidLine, Qt::FlatCap));
        m_painter->drawLine(QPointF(item.x1, item.y1), QPointF(item.x2, item.y2));
        break;
    case TabItem::Kind::Dot:
        m_painter->setPen(Qt::NoPen);
        m_painter->setBrush(color);
        m_painter->drawEllipse(QPointF(item.x1, item.y1), item.x2, item.x2);
        break;
    case TabItem::Kind::Note: // a note head, tilted as engraved
        m_painter->save();
        m_painter->translate(item.x1, item.y1);
        m_painter->rotate(-20.0);
        m_painter->setPen(QPen(color, item.filled ? 1.0 : 1.4));
        m_painter->setBrush(item.filled ? QBrush(color) : QBrush(Qt::NoBrush));
        m_painter->drawEllipse(QPointF(0, 0), item.x2, item.y2);
        m_painter->restore();
        break;
    case TabItem::Kind::Arc: { // thicker in the middle
        const double mid = (item.x1 + item.x2) / 2.0;
        const double thick = item.size > 0 ? 1.6 : -1.6;
        QPainterPath path(QPointF(item.x1, item.y1));
        path.quadTo(mid, item.y1 - 2.0 * item.size - thick, item.x2, item.y2);
        path.quadTo(mid, item.y1 - 2.0 * item.size + thick, item.x1, item.y1);
        m_painter->setPen(QPen(color, 0.5));
        m_painter->setBrush(color);
        m_painter->drawPath(path);
        break;
    }
    case TabItem::Kind::Text: {
        QFont &f = item.music ? m_music : m_font;
        f.setPixelSize(std::max(1, int(std::lround(item.size))));
        f.setBold(item.bold);
        m_painter->setFont(f);
        const QString text = QString::fromStdString(item.text);
        const QFontMetricsF metrics(f);
        const double w = metrics.horizontalAdvance(text);
        const double x = item.align < 0 ? item.x1 : item.align > 0 ? item.x1 - w : item.x1 - w / 2.0;
        const QRectF box(x - 1.5, item.y1 - metrics.height() / 2.0, w + 3.0, metrics.height());
        if (item.knockout)
            m_painter->fillRect(box.adjusted(0, 2, 0, -2), m_ink.paper);
        m_painter->setPen(color);
        m_painter->drawText(box, Qt::AlignCenter | Qt::TextDontClip | Qt::TextSingleLine, text);
        break;
    }
    }
}
