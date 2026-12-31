#pragma once

#include <QColor>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// A skin: the desktop's shapes, edges, metrics, colors, fonts and wallpaper,
// read from a folder (skins/README.md). It's data only: skin.ini and the
// files it names, never code. The compositor reads the same file for the
// window frames (compositor/skin.c) and takes and refuses the same ones.
//
// "windows95" is the desktop's own look, built in: what a missing or broken
// skin falls back to.
class Skin
{
public:
    static const QString DefaultId; // "windows95"

    QString id = DefaultId;
    QString name = QStringLiteral("Windows 95");
    QString folder;                  // "" for the built-in values
    bool flat = false;               // thin lines and rounded corners, not Win95's 3D edges
    bool square = false;             // 3D edges too, but NeXTSTEP's shapes (Style=square)
    QHash<QString, QColor> colors;   // empty: the color scheme's
    QHash<QString, int> metrics;
    QString fontFamily = QStringLiteral("Liberation Sans");
    QString headingFamily = QStringLiteral("Liberation Sans");
    QString clockFamily = QStringLiteral("Liberation Sans");
    QStringList fontFiles;           // absolute
    bool sharpText = false;          // strokes on whole pixels ([Fonts] Sharp=true)
    QString wallpaper;               // absolute, "" for none of its own
    QString wallpaperMode = QStringLiteral("center");
    bool sidebar = true;             // the Start menu's
    // its own icons, by name: SVG files (icons/), and simpler ones for 20
    // pixels and less (icons/small/) or for one size, with lines on whole
    // pixels (icons/16/, 20/ and 24/). What it has none for is Windows 95's.
    QHash<QString, QString> icons, smallIcons;
    QHash<int, QHash<QString, QString>> sizedIcons;
    // other companies' programs' icons in its own color (its accentText),
    // not as they are ([Icons] Programs=tint)
    bool tintPrograms = false;
    QString startLabel;              // the Start button's ("" for "Start")
    bool startCurved = false;        // it's a curved shape with the icon only (CurvedStart95.qml)
    bool titleCentered = false;      // window titles in the middle, not at the left
    QString heading;                 // above the Start menu's entries ("" for none)

    bool ownColors() const { return !colors.isEmpty(); }
    // shapes, metrics and fonts by name, for Theme.qml
    QVariantMap style() const;
    // the first of these names it has an icon for, as a URL ("" for none)
    QString icon(const QStringList &names, int size) const;
    // makes its fonts available to this program (once)
    void loadFonts() const;
    // draws this program's text its way, in the windows it has and new ones
    void applyText() const;

    // the skin of that name; false (and *error) if there's none or it's broken
    static bool load(const QString &id, Skin *skin, QString *error = nullptr);
    // every skin there is that works, Windows 95 first
    static QList<Skin> all();
    // where skins are looked for
    static QStringList folders();
};
