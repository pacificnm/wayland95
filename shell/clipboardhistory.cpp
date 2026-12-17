#include "clipboardhistory.h"

#include <QBuffer>
#include <QClipboard>
#include <QGuiApplication>
#include <QImageReader>
#include <QMimeData>
#include <QQmlEngine>
#include <QSocketNotifier>
#include <QThreadPool>
#include <QTimer>
#include <QtWaylandClient/private/qwaylanddisplay_p.h>
#include <QtWaylandClient/private/qwaylandinputdevice_p.h>
#include <QtWaylandClient/private/qwaylandintegration_p.h>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>

using namespace QtWaylandClient;

ClipboardHistory *ClipboardHistory::s_instance = nullptr;

// offered alongside what we put back, so we know it's ours when it comes
// round again (and don't read it back)
static const QString kOwnMime = QStringLiteral("application/x-wayland95-clipboard-history");
// text, as programs offer and ask for it (best first)
static const QStringList kTextMimes = {
    QStringLiteral("text/plain;charset=utf-8"), QStringLiteral("UTF8_STRING"), QStringLiteral("text/plain"),
    QStringLiteral("TEXT"), QStringLiteral("STRING"),
};
// what password managers mark their copies with (KeePassXC, KDE's...)
static const QString kSecretHint = QStringLiteral("x-kde-passwordManagerHint");
static constexpr int kThumbSize = 256;

static void flushDisplay()
{
    if (auto *integration = QWaylandIntegration::instance())
        wl_display_flush(integration->display()->wl_display());
}

// ------------------------------------------------- what's on offer

class ClipboardOffer : public QtWayland::zwlr_data_control_offer_v1
{
public:
    explicit ClipboardOffer(::zwlr_data_control_offer_v1 *offer) : QtWayland::zwlr_data_control_offer_v1(offer) {}
    ~ClipboardOffer() override { destroy(); }
    QStringList mimeTypes;

protected:
    void zwlr_data_control_offer_v1_offer(const QString &mime) override { mimeTypes.append(mime); }
};

// ------------------------------------------------- the seat's clipboard

class ClipboardDevice : public QtWayland::zwlr_data_control_device_v1
{
public:
    ClipboardDevice(ClipboardHistory *owner, ::zwlr_data_control_device_v1 *device)
        : QtWayland::zwlr_data_control_device_v1(device), m_owner(owner) {}
    ~ClipboardDevice() override
    {
        qDeleteAll(m_offers);
        if (object())
            destroy();
    }
    // an offer announced but not (yet) the selection
    ClipboardOffer *take(::zwlr_data_control_offer_v1 *id)
    {
        for (int i = 0; i < m_offers.size(); ++i)
            if (m_offers[i]->object() == id)
                return m_offers.takeAt(i);
        return nullptr;
    }

protected:
    void zwlr_data_control_device_v1_data_offer(::zwlr_data_control_offer_v1 *id) override
    {
        m_offers.append(new ClipboardOffer(id));
    }
    void zwlr_data_control_device_v1_selection(::zwlr_data_control_offer_v1 *id) override
    {
        m_owner->selectionChanged(id ? take(id) : nullptr);
    }
    void zwlr_data_control_device_v1_primary_selection(::zwlr_data_control_offer_v1 *id) override
    {
        // (middle-click paste isn't kept)
        if (id)
            delete take(id);
    }
    void zwlr_data_control_device_v1_finished() override { m_owner->deviceGone(); }

private:
    ClipboardHistory *m_owner;
    QList<ClipboardOffer *> m_offers;
};

// ------------------------------------------------- one entry put back

class ClipboardSource : public QtWayland::zwlr_data_control_source_v1
{
public:
    ClipboardSource(ClipboardHistory *owner, ::zwlr_data_control_source_v1 *source, int entryId)
        : QtWayland::zwlr_data_control_source_v1(source), m_owner(owner), entryId(entryId) {}
    ~ClipboardSource() override { destroy(); }
    const int entryId;

protected:
    void zwlr_data_control_source_v1_send(const QString &mime, int32_t fd) override
    {
        const int i = m_owner->indexOf(entryId);
        QByteArray data;
        if (i >= 0)
            data = m_owner->dataFor(m_owner->m_entries[i], mime);
        // written off the main thread: the reader may be slow (or be us)
        QThreadPool::globalInstance()->start([fd, data] {
            // a reader that goes away mustn't take the desktop with it
            sigset_t pipe;
            sigemptyset(&pipe);
            sigaddset(&pipe, SIGPIPE);
            pthread_sigmask(SIG_BLOCK, &pipe, nullptr);
            fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
            qint64 done = 0;
            while (done < data.size()) {
                const ssize_t n = ::write(fd, data.constData() + done, size_t(data.size() - done));
                if (n < 0 && errno == EINTR)
                    continue;
                if (n <= 0)
                    break;
                done += n;
            }
            ::close(fd);
        });
    }
    void zwlr_data_control_source_v1_cancelled() override { m_owner->sourceCancelled(this); }

private:
    ClipboardHistory *m_owner;
};

// ------------------------------------------------- reading the clipboard

class ClipboardRead : public QObject
{
public:
    ClipboardRead(ClipboardHistory *owner, ClipboardOffer *offer, const QString &mime, bool image)
        : QObject(owner), mime(mime), image(image), m_owner(owner)
    {
        int fds[2];
        if (pipe2(fds, O_CLOEXEC | O_NONBLOCK) != 0) {
            QTimer::singleShot(0, this, [this] { finish(false); });
            return;
        }
        offer->receive(mime, fds[1]);
        ::close(fds[1]);
        flushDisplay();
        m_fd = fds[0];
        m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
        connect(m_notifier, &QSocketNotifier::activated, this, &ClipboardRead::readSome);
        // a program that never answers
        QTimer::singleShot(5000, this, [this] { finish(false); });
    }
    ~ClipboardRead() override
    {
        if (m_fd >= 0)
            ::close(m_fd);
    }
    const QString mime;
    const bool image;

private:
    void readSome()
    {
        const qint64 limit = image ? ClipboardHistory::kMaxImageBytes : ClipboardHistory::kMaxTextBytes;
        char buf[65536];
        for (;;) {
            const ssize_t n = ::read(m_fd, buf, sizeof buf);
            if (n > 0) {
                m_data.append(buf, n);
                if (m_data.size() > limit) {
                    std::fprintf(stderr, "win95shell: clipboard: too big to keep (over %lld MB)\n",
                                 static_cast<long long>(limit / (1024 * 1024)));
                    finish(false);
                    return;
                }
                continue;
            }
            if (n == 0) {
                finish(true);
                return;
            }
            if (errno == EINTR)
                continue;
            if (errno != EAGAIN)
                finish(false);
            return;
        }
    }
    void finish(bool ok)
    {
        if (m_done)
            return;
        m_done = true;
        if (m_notifier)
            m_notifier->setEnabled(false);
        m_owner->readDone(this, mime, image, m_data, ok);
        deleteLater();
    }

    ClipboardHistory *m_owner;
    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
    QByteArray m_data;
    bool m_done = false;
};

// ------------------------------------------------- its pictures

class ClipboardImageProvider : public QQuickImageProvider
{
public:
    ClipboardImageProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override
    {
        QImage image;
        if (ClipboardHistory *history = ClipboardHistory::instance()) {
            QMutexLocker lock(&history->m_thumbsLock);
            image = history->m_thumbs.value(id.section(QLatin1Char('?'), 0, 0).toInt());
        }
        if (!image.isNull() && requested.isValid() && !requested.isEmpty())
            image = image.scaled(requested, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (size)
            *size = image.size();
        return image;
    }
};

QQuickImageProvider *ClipboardHistory::imageProvider() { return new ClipboardImageProvider; }

// ------------------------------------------------- the history

ClipboardHistory::ClipboardHistory(QObject *parent) : QObject(parent)
{
    s_instance = this;
    m_manager = new DataControlManager;
    m_manager->setParent(this);
    connect(m_manager, &QWaylandClientExtension::activeChanged, this, &ClipboardHistory::setUp);
    setUp();
}

ClipboardHistory::~ClipboardHistory()
{
    delete m_read;
    delete m_source;
    delete m_offer;
    delete m_device;
    if (s_instance == this)
        s_instance = nullptr;
}

ClipboardHistory *ClipboardHistory::create(QQmlEngine *, QJSEngine *)
{
    ClipboardHistory *history = s_instance ? s_instance : new ClipboardHistory(qGuiApp);
    QQmlEngine::setObjectOwnership(history, QQmlEngine::CppOwnership);
    return history;
}

void ClipboardHistory::setUp()
{
    if (m_device || !m_manager->isActive())
        return;
    auto *integration = QWaylandIntegration::instance();
    QWaylandInputDevice *seat = integration ? integration->display()->defaultInputDevice() : nullptr;
    if (!seat) {
        // (the seat comes a moment after the protocols)
        if (++m_setUpTries < 50)
            QTimer::singleShot(100, this, &ClipboardHistory::setUp);
        return;
    }
    m_device = new ClipboardDevice(this, m_manager->get_data_device(seat->wl_seat()));
    flushDisplay();
    std::fprintf(stderr, "win95shell: clipboard: watching it (data-control v%d)\n", int(m_manager->QtWayland::zwlr_data_control_manager_v1::version()));
    emit availableChanged();
}

void ClipboardHistory::deviceGone()
{
    // (the seat went away; the device is dead already. Let go of it once
    // its own event is over)
    delete m_read;
    delete m_offer;
    m_offer = nullptr;
    ClipboardDevice *device = m_device;
    m_device = nullptr;
    QTimer::singleShot(0, this, [device] { delete device; });
    emit availableChanged();
    m_setUpTries = 0;
    QTimer::singleShot(500, this, &ClipboardHistory::setUp);
}

void ClipboardHistory::selectionChanged(ClipboardOffer *offer)
{
    delete m_read;
    delete m_offer;
    m_offer = offer;
    if (!offer) {
        if (m_currentId != -1) {
            m_currentId = -1;
            emit entriesChanged();
        }
        return;
    }
    const QStringList &mimes = offer->mimeTypes;
    // ours (use()): already at the top, and current
    if (mimes.contains(kOwnMime))
        return;
    if (mimes.contains(kSecretHint)) {
        std::fprintf(stderr, "win95shell: clipboard: a password, not kept\n");
        m_currentId = -1;
        emit entriesChanged();
        return;
    }
    QString mime;
    bool image = false;
    for (const QString &m : kTextMimes)
        if (mimes.contains(m)) {
            mime = m;
            break;
        }
    if (mime.isEmpty()) {
        if (mimes.contains(QStringLiteral("image/png"))) {
            mime = QStringLiteral("image/png");
        } else {
            const QList<QByteArray> readable = QImageReader::supportedMimeTypes();
            for (const QString &m : mimes)
                if (m.startsWith(QLatin1String("image/")) && readable.contains(m.toLatin1())) {
                    mime = m;
                    break;
                }
        }
        image = !mime.isEmpty();
    }
    if (mime.isEmpty()) {
        // (files, rich text only...: nothing we can show)
        m_currentId = -1;
        emit entriesChanged();
        return;
    }
    // what the shell itself put there (Qt's own clipboard, the screen
    // capture tool): Qt writes it on our own thread, so take it from Qt
    QClipboard *qtClipboard = QGuiApplication::clipboard();
    if (qtClipboard->ownsClipboard()) {
        if (const QMimeData *data = qtClipboard->mimeData()) {
            QByteArray bytes;
            if (image && data->hasImage()) {
                QBuffer buffer(&bytes);
                buffer.open(QIODevice::WriteOnly);
                qvariant_cast<QImage>(data->imageData()).save(&buffer, "PNG");
                mime = QStringLiteral("image/png");
            } else if (!image) {
                bytes = data->text().toUtf8();
            }
            readDone(nullptr, mime, image, bytes, !bytes.isEmpty());
            return;
        }
    }
    m_read = new ClipboardRead(this, offer, mime, image);
}

void ClipboardHistory::readDone(ClipboardRead *read, const QString &mime, bool image, const QByteArray &data, bool ok)
{
    if (read && read == m_read)
        m_read = nullptr;
    if (!ok || data.isEmpty()) {
        m_currentId = -1;
        emit entriesChanged();
        return;
    }
    Entry entry;
    entry.image = image;
    entry.time = QDateTime::currentDateTime();
    if (entry.image) {
        QBuffer buffer;
        buffer.setData(data);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer);
        entry.size = reader.size();
        if (!entry.size.isValid()) {
            std::fprintf(stderr, "win95shell: clipboard: a picture we can't read (%s)\n", qPrintable(mime));
            return;
        }
        entry.mime = mime;
        entry.data = data;
    } else {
        entry.mime = QStringLiteral("text/plain;charset=utf-8");
        entry.data = data;
        // (STRING and TEXT are Latin-1, or close enough)
        const QString text = (mime == QLatin1String("STRING") || mime == QLatin1String("TEXT"))
            ? QString::fromLatin1(data) : QString::fromUtf8(data);
        if (text.trimmed().isEmpty())
            return;
        entry.data = text.toUtf8();
        entry.preview = text.left(400).simplified();
        if (entry.preview.size() > 200)
            entry.preview = entry.preview.left(200) + QStringLiteral("…");
    }
    add(std::move(entry));
}

void ClipboardHistory::add(Entry entry)
{
    // the same again: moved to the top
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].image == entry.image && m_entries[i].data == entry.data) {
            Entry old = m_entries.takeAt(i);
            old.time = entry.time;
            m_currentId = old.id;
            m_entries.prepend(std::move(old));
            emit entriesChanged();
            return;
        }
    }
    entry.id = m_nextId++;
    if (entry.image) {
        QBuffer buffer(&entry.data);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer);
        const QSize size = entry.size;
        if (size.width() > kThumbSize || size.height() > kThumbSize)
            reader.setScaledSize(size.scaled(kThumbSize, kThumbSize, Qt::KeepAspectRatio));
        setThumbnail(entry.id, reader.read());
        std::fprintf(stderr, "win95shell: clipboard: a picture kept (%dx%d, %s)\n", size.width(), size.height(),
                     qPrintable(entry.mime));
    } else {
        std::fprintf(stderr, "win95shell: clipboard: text kept (%lld bytes)\n", static_cast<long long>(entry.data.size()));
    }
    m_currentId = entry.id;
    m_entries.prepend(std::move(entry));
    trim();
    emit entriesChanged();
}

void ClipboardHistory::trim()
{
    qint64 total = 0;
    for (int i = 0; i < m_entries.size(); ++i) {
        total += m_entries[i].data.size();
        // (the newest is always kept)
        if (i > 0 && (i >= kMaxEntries || total > kMaxTotalBytes)) {
            while (m_entries.size() > i) {
                setThumbnail(m_entries.last().id, QImage());
                m_entries.removeLast();
            }
            break;
        }
    }
}

void ClipboardHistory::setThumbnail(int id, const QImage &image)
{
    QMutexLocker lock(&m_thumbsLock);
    if (image.isNull())
        m_thumbs.remove(id);
    else
        m_thumbs.insert(id, image);
}

int ClipboardHistory::indexOf(int id) const
{
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].id == id)
            return i;
    return -1;
}

QVariantList ClipboardHistory::entries() const
{
    QVariantList list;
    for (const Entry &e : m_entries) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), e.id);
        m.insert(QStringLiteral("kind"), e.image ? QStringLiteral("image") : QStringLiteral("text"));
        m.insert(QStringLiteral("text"), e.preview);
        m.insert(QStringLiteral("width"), e.size.width());
        m.insert(QStringLiteral("height"), e.size.height());
        m.insert(QStringLiteral("bytes"), e.data.size());
        m.insert(QStringLiteral("time"), e.time);
        m.insert(QStringLiteral("current"), e.id == m_currentId);
        list.append(m);
    }
    return list;
}

QByteArray ClipboardHistory::dataFor(const Entry &entry, const QString &mime) const
{
    if (mime == kOwnMime)
        return QByteArray();
    if (!entry.image) {
        if (mime == QLatin1String("STRING") || mime == QLatin1String("TEXT"))
            return QString::fromUtf8(entry.data).toLatin1();
        return entry.data;
    }
    if (mime == entry.mime)
        return entry.data;
    // another picture format (we offer PNG for all of them)
    QImage image = QImage::fromData(entry.data);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, mime.mid(6).toUpper().toLatin1().constData());
    return bytes;
}

void ClipboardHistory::use(int id)
{
    const int i = indexOf(id);
    if (i < 0 || !m_device)
        return;
    Entry entry = m_entries.takeAt(i);
    entry.time = QDateTime::currentDateTime();
    m_entries.prepend(entry);

    delete m_source;
    m_source = new ClipboardSource(this, m_manager->create_data_source(), id);
    if (entry.image) {
        m_source->offer(entry.mime);
        if (entry.mime != QLatin1String("image/png"))
            m_source->offer(QStringLiteral("image/png"));
    } else {
        for (const QString &m : kTextMimes)
            m_source->offer(m);
    }
    m_source->offer(kOwnMime);
    m_device->set_selection(m_source->object());
    flushDisplay();
    m_currentId = id;
    std::fprintf(stderr, "win95shell: clipboard: an earlier %s put back\n", entry.image ? "picture" : "text");
    emit entriesChanged();
}

void ClipboardHistory::sourceCancelled(ClipboardSource *source)
{
    if (source == m_source)
        m_source = nullptr;
    // (once its own event is over)
    QTimer::singleShot(0, this, [source] { delete source; });
}

void ClipboardHistory::remove(int id)
{
    const int i = indexOf(id);
    if (i < 0)
        return;
    m_entries.removeAt(i);
    setThumbnail(id, QImage());
    emit entriesChanged();
}

void ClipboardHistory::clear()
{
    if (m_device) {
        // (an empty selection: the clipboard has nothing on it)
        m_device->set_selection(nullptr);
        flushDisplay();
    }
    delete m_read;
    m_entries.clear();
    {
        QMutexLocker lock(&m_thumbsLock);
        m_thumbs.clear();
    }
    m_currentId = -1;
    std::fprintf(stderr, "win95shell: clipboard: cleared\n");
    emit entriesChanged();
}
