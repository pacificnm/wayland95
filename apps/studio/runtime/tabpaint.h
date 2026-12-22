#pragma once

#include "tabengine/TabLayout.h"

#include <QColor>
#include <QFont>

class QPainter;

// Puts a laid-out tab's items on a QPainter: the TabPlayer's, and a printed page's.
struct TabInk
{
    QColor paper, ink, faint, accent;
};

QFont tabFont();

class TabPen
{
public:
    TabPen(QPainter *painter, const TabInk &ink);
    void draw(const tabengine::TabItem &item);

private:
    QPainter *m_painter;
    TabInk m_ink;
    QFont m_font, m_music;
};
