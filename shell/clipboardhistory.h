#pragma once

// The clipboard's history for win95shell's clipboard icon (ClipboardTray.qml):
// what's been copied, text and pictures, newest first; any of it put back on
// the clipboard; the clipboard (and the history) cleared. It watches the
// clipboard whichever program has it, through wlr-data-control (the
// compositor offers it to the shell), and puts things back the same way.
//
// The history is only kept in memory, never on disk, and what a password
// manager copies (x-kde-passwordManagerHint: secret) isn't kept at all.
// Exposed to QML as the singleton `ClipboardHistory`; its pictures are
// "image://clipboard/<id>".

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QQuickImageProvider>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <QtWaylandClient/QWaylandClientExtensionTemplate>

#include "qwayland-wlr-data-control-unstable-v1.h"

class QQmlEngine;
class QJSEngine;
class ClipboardDevice;
class ClipboardOffer;
class ClipboardSource;
class ClipboardRead;

class DataControlManager : public QWaylandClientExtensionTemplate<DataControlManager>,
                           public QtWayland::zwlr_data_control_manager_v1
{
    Q_OBJECT
public:
    DataControlManager() : QWaylandClientExtensionTemplate<DataControlManager>(2) { initialize(); }
};

class ClipboardHistory : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // whether the compositor lets the shell see the clipboard at all
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    // newest first: [{ id, kind: "text"|"image", text (a preview, for
    // text), width, height (for pictures), bytes, time, current }]
    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)
    Q_PROPERTY(int count READ count NOTIFY entriesChanged)
    // the entry on the clipboard now, or -1 (empty, or something not kept)
    Q_PROPERTY(int currentId READ currentId NOTIFY entriesChanged)

public:
    // (no default: QML would make its own rather than ask create())
    explicit ClipboardHistory(QObject *parent);
    ~ClipboardHistory() override;
    static ClipboardHistory *instance() { return s_instance; }
    static ClipboardHistory *create(QQmlEngine *, QJSEngine *);
    // for image://clipboard/<id>
    static QQuickImageProvider *imageProvider();

    bool available() const { return m_device != nullptr; }
    QVariantList entries() const;
    int count() const { return int(m_entries.size()); }
    int currentId() const { return m_currentId; }

    // puts an entry back on the clipboard (and at the top of the list)
    Q_INVOKABLE void use(int id);
    // takes an entry out of the history (not off the clipboard)
    Q_INVOKABLE void remove(int id);
    // empties the clipboard and the history
    Q_INVOKABLE void clear();

    // how many are kept, and how big each can be
    static constexpr int kMaxEntries = 30;
    static constexpr qint64 kMaxTextBytes = 4 * 1024 * 1024;
    static constexpr qint64 kMaxImageBytes = 48 * 1024 * 1024;
    static constexpr qint64 kMaxTotalBytes = 256 * 1024 * 1024;

Q_SIGNALS:
    void availableChanged();
    void entriesChanged();

private:
    friend class ClipboardDevice;
    friend class ClipboardSource;
    friend class ClipboardRead;

    struct Entry {
        int id = 0;
        bool image = false;
        QString mime;       // what `data` is (image/png...; text: UTF-8)
        QByteArray data;
        QString preview;    // text: the start of it, on one line
        QSize size;         // pictures
        QDateTime time;
    };

    void setUp();
    void deviceGone();
    void selectionChanged(ClipboardOffer *offer);
    void readDone(ClipboardRead *read, const QString &mime, bool image, const QByteArray &data, bool ok);
    void add(Entry entry);
    void trim();
    void sourceCancelled(ClipboardSource *source);
    QByteArray dataFor(const Entry &entry, const QString &mime) const;
    int indexOf(int id) const;
    void setThumbnail(int id, const QImage &image);

    static ClipboardHistory *s_instance;

    DataControlManager *m_manager = nullptr;
    ClipboardDevice *m_device = nullptr;
    ClipboardOffer *m_offer = nullptr;        // the clipboard's now
    QPointer<ClipboardRead> m_read;           // reading it
    ClipboardSource *m_source = nullptr;      // ours, when we put something back
    QList<Entry> m_entries;                   // newest first
    int m_nextId = 1;
    int m_currentId = -1;
    int m_setUpTries = 0;

    // pictures for image://clipboard (asked for off the main thread)
    mutable QMutex m_thumbsLock;
    QHash<int, QImage> m_thumbs;
    friend class ClipboardImageProvider;
};
