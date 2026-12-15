#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

// Start > Programs as you've made it (Control Panel > Taskbar > Start Menu
// Programs): programs hidden, moved to another folder or renamed, and
// programs of your own added. Kept in ~/.config/wayland95/startmenu.json;
// the Start menu sees a change as soon as it's saved (every process
// watches the file).
//
// Programs are named by a key: an installed program by its desktop file
// ID ("org.gnome.Chess.desktop"), one of Wayland 95's own by "own:" and
// its program ("own:win95calc"), one you added by "added:" and its id.
//
//   config: { hidden: [key...], folders: { key: folder }, names: { key: label },
//             added: [{ id, label, program, args: [...], folder }] }
//
// Exposed to QML as the singleton `StartMenuConfig`.
class StartMenuConfig : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QVariantMap config READ config NOTIFY changed)
    // Wayland 95's own programs, where they go: [{ key, label, icon, program, folder }]
    Q_PROPERTY(QVariantList ownPrograms READ ownPrograms CONSTANT)
    // Start > Programs' folders (an installed program's by its categories)
    Q_PROPERTY(QStringList folders READ folders CONSTANT)

public:
    explicit StartMenuConfig(QObject *parent = nullptr);

    QVariantMap config() const { return m_config; }
    QVariantList ownPrograms() const;
    QStringList folders() const;

    // the folder an installed program goes in, by its categories
    static QString folderFor(const QStringList &categories);

    // the installed programs (as Start > Programs lists them before any
    // changes): [{ key, label, iconSource, folder, comment }]
    Q_INVOKABLE QVariantList installedPrograms() const;
    // writes the config (see above); "" or what went wrong
    Q_INVOKABLE QString save(const QVariantMap &config);
    // a command line as a program and its arguments: { program, args },
    // and `found`: whether the program can be run
    Q_INVOKABLE QVariantMap splitCommand(const QString &command) const;

signals:
    void changed();

private:
    void load();
    void watch();

    QVariantMap m_config;
    QFileSystemWatcher m_watcher;
    QTimer m_reload;
};
