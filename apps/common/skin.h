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
    QHash<QString, QColor> colors;   // empty: the color scheme's
    QHash<QString, int> metrics;
    QString fontFamily = QStringLiteral("Liberation Sans");
    QString headingFamily = QStringLiteral("Liberation Sans");
    QString clockFamily = QStringLiteral("Liberation Sans");
    QStringList fontFiles;           // absolute
    QString wallpaper;               // absolute, "" for none of its own
    QString wallpaperMode = QStringLiteral("center");
    bool sidebar = true;             // the Start menu's
    QString heading;                 // above the Start menu's entries ("" for none)

    bool ownColors() const { return !colors.isEmpty(); }
    // shapes, metrics and fonts by name, for Theme.qml
    QVariantMap style() const;
    // makes its fonts available to this program (once)
    void loadFonts() const;

    // the skin of that name; false (and *error) if there's none or it's broken
    static bool load(const QString &id, Skin *skin, QString *error = nullptr);
    // every skin there is that works, Windows 95 first
    static QList<Skin> all();
    // where skins are looked for
    static QStringList folders();
};
