#pragma once

#include <QQuickImageProvider>
#include <QString>
#include <QStringList>

// A program's .desktop file (the freedesktop Desktop Entry spec):
// [Desktop Entry] only, unlocalized keys.
struct DesktopEntry
{
    QString id;          // e.g. "org.gnome.Chess.desktop"
    QString path;
    QString name, genericName, comment, icon, exec, tryExec;
    QStringList categories, keywords, onlyShowIn, notShowIn;
    QStringList mimeTypes; // MimeType: the file types it opens
    bool application = false;
    bool terminal = false;
    bool noDisplay = false;
    bool hidden = false;
    // X-GNOME-Autostart-enabled=false: an autostart entry that's turned off
    bool autostartOff = false;
    // X-Wayland95-Icon: a shortcut to one of Wayland 95's own programs
    // names its drawn icon (MenuIcon's kind: "calc", "notepad"...)
    QString wayland95Icon;

    static DesktopEntry read(const QString &path, const QString &id = QString());
    // should appear in menus: an application, not hidden, runnable
    bool visible() const;
    // Exec split into program and arguments, field codes (%f, %U...) removed
    QStringList command() const;
    // the command lines that open `files` (local paths) with it, the spec's
    // field codes expanded: %F/%U take them all, %f/%u one each (a command
    // per file), %u/%U as file:// URLs; with no file code they're added at
    // the end. Empty if it has no Exec.
    QList<QStringList> commandsFor(const QStringList &files) const;
    // can run here: an application with an Exec, not Hidden, shown in
    // Wayland 95 (OnlyShowIn/NotShowIn), its TryExec there. NoDisplay ones
    // count: they open files without being in menus.
    bool runnable() const;

    // where .desktop files live, most important first: the user's own,
    // Flatpak's exports, then XDG_DATA_DIRS
    static QStringList applicationDirs();
    // every visible program, by desktop file ID (the user's own win)
    static QList<DesktopEntry> all();
    // every runnable() program, NoDisplay ones too (for file types)
    static QList<DesktopEntry> allRunnable();
    // the entry for a desktop file ID ("org.gnome.eog.desktop"), from the
    // first applications dir that has it; its `path` is empty if none does
    static DesktopEntry find(const QString &id);
};

// The URL QML should use for an icon name or path from a .desktop file:
// "image://appicon/<name>", "file:///path", or "" when there's no such icon.
QString appIconUrl(const QString &icon);

// image://appicon/<icon name or path>: a program's icon from the icon
// themes (hicolor and friends), /usr/share/pixmaps or Flatpak's exports.
class AppIconProvider : public QQuickImageProvider
{
public:
    AppIconProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
    // the file for an icon name, or "" (cached)
    static QString find(const QString &name);
};
