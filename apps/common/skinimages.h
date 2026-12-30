#pragma once

#include <QColor>
#include <QImage>
#include <QQuickImageProvider>

// Another program's icon in a skin's own color: its light and dark parts
// (whatever its colors) as light and dark shades of `line`, so it stays
// recognizable. The program's files aren't touched. With `keepSignals`, small
// red, orange, yellow or green parts keep their color: a tray icon's way
// of saying something.
QImage tintProgramIcon(const QImage &icon, const QColor &line, bool keepSignals = false);

// image://skin/..., what a skin's pictures need doing to before they're shown
// (Wayland95Settings::skinMark() and programIcon() make the addresses):
//   mark/AARRGGBB/FILE            one of its SVG files, drawn in that color
//   app/AARRGGBB/AARRGGBB/ICON    a program's icon tinted the first color, on a
//                                 rounded tile of the second (from 24 pixels up)
// FILE and ICON (a file, or an icon theme's name) are base64url.
class SkinImageProvider : public QQuickImageProvider
{
public:
    SkinImageProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
    static QString encode(const QString &text);
};
