#include "appfiles.h"

#include "apphttp.h"
#include "appsystem.h"
#include "soundfiles.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJSEngine>
#include <QPainter>
#include <QSaveFile>
#include <QThread>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QUrl>

#include <cerrno>
#include <cstring>
#include <functional>
#include <unistd.h>

#include <memory>

namespace {

QString expand(const QString &path)
{
    QString p = path.trimmed();
    if (p.startsWith(QLatin1String("file://")))
        p = QUrl(p).toLocalFile();
    return AppSystem::expand(p);
}

QVariantMap failed(const QString &error, const QString &path = QString())
{
    return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), error }, { QStringLiteral("path"), path } };
}

QVariantMap plainMap(const QJSValue &v)
{
    return v.isUndefined() || v.isNull() || v.isCallable() ? QVariantMap() : v.toVariant().toMap();
}

// whether `path` is `folder` or inside it (both as they really are: links followed)
bool inside(const QString &path, const QString &folder)
{
    if (folder.isEmpty())
        return false;
    QString f = QFileInfo(folder).canonicalFilePath();
    if (f.isEmpty())
        f = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
    return path == f || path.startsWith(f.endsWith(QLatin1Char('/')) ? f : f + QLatin1Char('/'));
}

} // namespace

AppFiles::AppFiles(QJSEngine *engine, bool testing, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_testing(testing)
{
}

QJSValue AppFiles::offThread(std::function<QVariantMap()> work, const QJSValue &fn)
{
    QJSValue d = HttpCore::deferred(m_engine);
    const QJSValue promise = d.property(QStringLiteral("promise"));
    auto result = std::make_shared<QVariantMap>();
    QThread *t = QThread::create([result, work]() { *result = work(); });
    connect(t, &QThread::finished, this, [this, t, result, fn, d]() mutable {
        t->deleteLater();
        const QJSValue value = m_engine->toScriptValue(*result);
        if (fn.isCallable()) {
            const QJSValue e = QJSValue(fn).call({ value });
            if (e.isError())
                reportCallbackError(e);
        }
        d.property(QStringLiteral("resolve")).call({ value });
    });
    t->start();
    return promise;
}

// --- tags --------------------------------------------------------------------------------

QJSValue AppFiles::writeTags(const QString &mp3, const QJSValue &tags, const QJSValue &options, const QJSValue &done)
{
    // (mp3, tags, fn) or (mp3, tags, options, fn)
    const QJSValue fn = options.isCallable() ? options : done;
    const QVariantMap o = plainMap(options), t = plainMap(tags);
    const QString path = expand(mp3);
    return offThread([path, t, o]() {
        if (!QFileInfo(path).isFile())
            return failed(QStringLiteral("there's no such file: %1").arg(path), path);
        const QString why = Id3::write(path, t, o);
        if (!why.isEmpty())
            return failed(why, path);
        return QVariantMap { { QStringLiteral("ok"), true }, { QStringLiteral("error"), QString() },
                             { QStringLiteral("path"), path } };
    }, fn);
}

// --- downloads ---------------------------------------------------------------------------

QJSValue AppFiles::downloadFile(const QString &url, const QString &path, const QJSValue &options, const QJSValue &done)
{
    const QJSValue fn = options.isCallable() ? options : done;
    const QVariantMap o = plainMap(options);
    QJSValue d = HttpCore::deferred(m_engine);
    const QJSValue promise = d.property(QStringLiteral("promise"));
    const QString target = expand(path);
    auto answer = [this, fn, d](const QVariantMap &r) mutable {
        const QJSValue value = m_engine->toScriptValue(r);
        if (fn.isCallable()) {
            const QJSValue e = QJSValue(fn).call({ value });
            if (e.isError())
                reportCallbackError(e);
        }
        d.property(QStringLiteral("resolve")).call({ value });
    };
    HttpCall call;
    call.url = QUrl(url.trimmed());
    if (!call.url.isValid() || (call.url.scheme() != QLatin1String("http") && call.url.scheme() != QLatin1String("https"))) {
        QVariantMap r = failed(QStringLiteral("%1 isn't a web address (http:// or https://)").arg(url), target);
        QMetaObject::invokeMethod(this, [answer, r]() mutable { answer(r); }, Qt::QueuedConnection);
        return promise;
    }
    if (target.isEmpty() || QFileInfo(target).isDir()) {
        QVariantMap r = failed(QStringLiteral("the path is a file's: %1").arg(path), target);
        QMetaObject::invokeMethod(this, [answer, r]() mutable { answer(r); }, Qt::QueuedConnection);
        return promise;
    }
    call.source = QStringLiteral("http");
    const QVariantMap headers = o.value(QStringLiteral("headers")).toMap();
    for (auto it = headers.cbegin(); it != headers.cend(); ++it)
        call.headers << qMakePair(it.key().toUtf8(), it.value().toString().toUtf8());
    if (o.contains(QStringLiteral("timeout")))
        call.timeoutMs = qMax(1, o.value(QStringLiteral("timeout")).toInt());
    if (o.contains(QStringLiteral("retries")))
        call.retries = qMax(0, o.value(QStringLiteral("retries")).toInt());
    HttpCore::instance()->send(call, this, [answer, target](const HttpResult &res) mutable {
        QVariantMap r { { QStringLiteral("status"), res.status }, { QStringLiteral("path"), target },
                        { QStringLiteral("contentType"), QString::fromUtf8(res.header("Content-Type")).section(QLatin1Char(';'), 0, 0).trimmed() },
                        { QStringLiteral("bytes"), 0 } };
        auto fail = [&](const QString &why) {
            r.insert(QStringLiteral("ok"), false);
            r.insert(QStringLiteral("error"), why);
            answer(r);
        };
        if (!res.answered())
            return fail(res.error.isEmpty() ? QStringLiteral("%1 didn't answer").arg(res.url.host()) : res.error);
        if (res.status < 200 || res.status >= 300)
            return fail(QStringLiteral("%1 said %2").arg(res.url.host()).arg(res.status));
        if (!QDir().mkpath(QFileInfo(target).absolutePath()))
            return fail(QStringLiteral("the folder %1 can't be made").arg(QFileInfo(target).absolutePath()));
        const QString part = target + QStringLiteral(".part");
        QFile f(part);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(res.raw) != res.raw.size() || !f.flush()) {
            const QString why = f.errorString();
            f.close();
            QFile::remove(part);
            return fail(QStringLiteral("can't write %1: %2").arg(target, why));
        }
        f.close();
        QFile::remove(target);
        if (!QFile::rename(part, target)) {
            QFile::remove(part);
            return fail(QStringLiteral("%1 can't be renamed to %2").arg(part, QFileInfo(target).fileName()));
        }
        r.insert(QStringLiteral("ok"), true);
        r.insert(QStringLiteral("error"), QString());
        r.insert(QStringLiteral("bytes"), qint64(res.raw.size()));
        answer(r);
    });
    return promise;
}

// --- pictures ------------------------------------------------------------------------------

QJSValue AppFiles::fit(const QString &src, const QString &out, const QJSValue &options, const QJSValue &done)
{
    const QJSValue fn = options.isCallable() ? options : done;
    const QVariantMap o = plainMap(options);
    const QString from = expand(src), to = expand(out);
    return offThread([from, to, o]() { return fitFile(from, to, o); }, fn);
}

QVariantMap AppFiles::fitFile(const QString &src, const QString &out, const QVariantMap &o)
{
    const int size = o.value(QStringLiteral("size"), 500).toInt();
    const QString format = o.value(QStringLiteral("format"), QStringLiteral("jpg")).toString().toLower();
    int quality = o.value(QStringLiteral("quality"), 90).toInt();
    const qint64 maxBytes = o.value(QStringLiteral("maxBytes"), 200000).toLongLong();
    if (size < 16 || size > 10000)
        return failed(QStringLiteral("size is in pixels, 16 to 10000"), out);
    const bool jpeg = format == QLatin1String("jpg") || format == QLatin1String("jpeg");
    if (!jpeg && format != QLatin1String("png"))
        return failed(QStringLiteral("format is \"jpg\" or \"png\""), out);
    if (quality < 1 || quality > 100)
        return failed(QStringLiteral("quality is 1 to 100"), out);

    QImageReader reader(src);
    reader.setAutoTransform(true);
    QImage image = reader.read(); // (a GIF's first frame)
    if (image.isNull()) {
        if (!QFileInfo::exists(src))
            return failed(QStringLiteral("there's no such file: %1").arg(src), out);
        const QByteArray kind = QImageReader::imageFormat(src);
        return failed(QStringLiteral("%1 can't be read as a picture%2").arg(QFileInfo(src).fileName(),
                      kind.isEmpty() ? QStringLiteral(" (not one this can read: JPEG, PNG, GIF, BMP%1)")
                                           .arg(QImageReader::supportedImageFormats().contains("webp") ? QStringLiteral(", WebP") : QString())
                                     : QStringLiteral(": ") + reader.errorString()), out);
    }
    QSize target = image.size();
    if (target.width() > size || target.height() > size)
        target.scale(size, size, Qt::KeepAspectRatio);

    QByteArray bytes;
    QImage made;
    for (int shrink = 0; shrink < 8; ++shrink) {
        made = image.size() == target ? image : image.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (jpeg) {
            // (no see-through in a JPEG: on white)
            QImage flat(made.size(), QImage::Format_RGB32);
            flat.fill(Qt::white);
            QPainter p(&flat);
            p.drawImage(0, 0, made);
            p.end();
            made = flat;
        }
        int q = quality;
        for (;;) {
            bytes.clear();
            QBuffer buf(&bytes);
            buf.open(QIODevice::WriteOnly);
            made.save(&buf, jpeg ? "JPEG" : "PNG", jpeg ? q : -1);
            if (!jpeg || bytes.size() <= maxBytes || q <= 30)
                break;
            q = std::max(30, q - 5);
        }
        quality = q;
        if (maxBytes <= 0 || bytes.size() <= maxBytes || target.width() < 64)
            break;
        target = QSize(int(target.width() * 0.85), int(target.height() * 0.85)); // still too big: smaller
        quality = o.value(QStringLiteral("quality"), 90).toInt();
    }
    if (bytes.isEmpty())
        return failed(QStringLiteral("the picture couldn't be made"), out);
    if (!QDir().mkpath(QFileInfo(out).absolutePath()))
        return failed(QStringLiteral("the folder %1 can't be made").arg(QFileInfo(out).absolutePath()), out);
    QSaveFile f(out);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit())
        return failed(QStringLiteral("can't write %1: %2").arg(out, f.errorString()), out);
    return { { QStringLiteral("ok"), true }, { QStringLiteral("error"), QString() }, { QStringLiteral("path"), out },
             { QStringLiteral("width"), made.width() }, { QStringLiteral("height"), made.height() },
             { QStringLiteral("bytes"), qint64(bytes.size()) }, { QStringLiteral("quality"), jpeg ? quality : 100 } };
}

// --- deleting ------------------------------------------------------------------------------

namespace {
// where a path really is: its nearest folder that's there with links
// followed, and the rest of it as it's written
QString realPath(const QString &p)
{
    QString path = QDir::cleanPath(QFileInfo(p).absoluteFilePath());
    QString rest;
    while (!path.isEmpty() && path != QLatin1String("/")) {
        const QFileInfo fi(path);
        if (fi.exists() && !fi.isSymLink()) {
            const QString c = fi.canonicalFilePath();
            return rest.isEmpty() ? c : c + QLatin1Char('/') + rest;
        }
        if (fi.isSymLink()) {
            // the link itself, in its folder as it really is
            const QString folder = QFileInfo(fi.absolutePath()).canonicalFilePath();
            const QString self = QDir(folder).filePath(fi.fileName());
            return rest.isEmpty() ? self : self + QLatin1Char('/') + rest;
        }
        rest = rest.isEmpty() ? fi.fileName() : fi.fileName() + QLatin1Char('/') + rest;
        path = fi.absolutePath();
    }
    return QLatin1Char('/') + rest;
}

QVariantMap done(const QString &path, const QVariantMap &more = {})
{
    QVariantMap m = more;
    m.insert(QStringLiteral("ok"), true);
    m.insert(QStringLiteral("error"), QString());
    m.insert(QStringLiteral("path"), path);
    return m;
}
} // namespace

QString AppFiles::mayChange(const QString &real, const QString &shown, const QStringList &allowed, const QString &what) const
{
    if (m_testing) {
        bool ok = inside(real, AppSystem::testFolder());
        for (const QString &a : allowed)
            ok = ok || inside(real, a);
        if (!ok)
            return QStringLiteral("in a test, only a file in Test.folder can be %1: %2").arg(what, shown);
        return QString();
    }
    bool ok = inside(real, QDir::homePath());
    for (const QString &a : allowed)
        ok = ok || inside(real, a);
    if (!ok)
        return QStringLiteral("%1 isn't in your home folder, the app's or on a removable drive: it isn't %2").arg(shown, what);
    return QString();
}

QVariantMap AppFiles::removeFile(const QString &path, const QStringList &allowed) const
{
    const QString p = expand(path);
    if (p.isEmpty())
        return failed(QStringLiteral("which file? (a path)"));
    const QFileInfo fi(p);
    if (!fi.exists() && !fi.isSymLink())
        return failed(QStringLiteral("there's no such file: %1").arg(p), p);
    if (fi.isDir() && !fi.isSymLink())
        return failed(QStringLiteral("%1 is a folder: removeFile deletes one file").arg(p), p);
    // where it really is: its folder with links followed, and its own name
    const QString folder = QFileInfo(fi.absolutePath()).canonicalFilePath();
    const QString real = QDir(folder).filePath(fi.fileName());
    const QString why = mayChange(real, p, allowed, QStringLiteral("deleted"));
    if (!why.isEmpty())
        return failed(why, p);
    QFile f(p);
    if (!f.remove())
        return failed(QStringLiteral("%1 can't be deleted: %2").arg(p, f.errorString()), p);
    return done(p);
}

QVariantMap AppFiles::removeEmptyFolders(const QString &path, const QStringList &allowed) const
{
    const QString p = expand(path);
    if (p.isEmpty())
        return failed(QStringLiteral("which folder? (a path)"));
    const QFileInfo fi(p);
    if (!fi.isDir())
        return failed(QStringLiteral("there's no such folder: %1").arg(p), p);
    const QString real = fi.canonicalFilePath();
    const QString why = mayChange(real, p, allowed, QStringLiteral("changed"));
    if (!why.isEmpty())
        return failed(why, p);
    QStringList removed;
    // (deepest first: a folder whose folders were all empty is empty then too)
    std::function<bool(const QString &)> clear = [&](const QString &dir) -> bool {
        bool empty = true;
        const QFileInfoList entries = QDir(dir).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const QFileInfo &e : entries) {
            if (e.isDir() && !e.isSymLink()) {
                if (clear(e.absoluteFilePath()) && QDir().rmdir(e.absoluteFilePath()))
                    removed << e.absoluteFilePath();
                else
                    empty = false;
            } else {
                empty = false;
            }
        }
        return empty;
    };
    clear(p);
    return done(p, { { QStringLiteral("removed"), removed } });
}

QVariantMap AppFiles::writeTextFile(const QString &path, const QString &text, const QVariantMap &options,
                                    const QStringList &allowed) const
{
    const QString p = expand(path);
    if (p.isEmpty() || !QDir::isAbsolutePath(p))
        return failed(QStringLiteral("where? (a whole path, such as ~/Music/list.m3u)"), p);
    if (QFileInfo(p).isDir())
        return failed(QStringLiteral("%1 is a folder").arg(p), p);
    const QString why = mayChange(realPath(p), p, allowed, QStringLiteral("written"));
    if (!why.isEmpty())
        return failed(why, p);
    const QString name = options.value(QStringLiteral("encoding"), QStringLiteral("utf-8")).toString().toLower();
    QByteArray data;
    bool bom = options.value(QStringLiteral("bom"), false).toBool();
    if (name == QLatin1String("utf-8") || name == QLatin1String("utf8")) {
        data = text.toUtf8();
    } else if (name == QLatin1String("utf-16") || name == QLatin1String("utf-16le") || name == QLatin1String("utf16")) {
        QStringEncoder enc(QStringConverter::Utf16LE);
        data = enc.encode(text);
        data.prepend("\xFF\xFE", 2); // (always with its BOM)
        bom = false;
    } else if (name == QLatin1String("latin1") || name == QLatin1String("latin-1") || name == QLatin1String("iso-8859-1")) {
        for (const QChar c : text)
            data.append(c.unicode() < 256 ? char(c.unicode()) : '?');
    } else {
        return failed(QStringLiteral("the encoding is \"utf-8\", \"utf-16\" or \"latin1\", not \"%1\"").arg(name), p);
    }
    if (bom)
        data.prepend("\xEF\xBB\xBF", 3);
    QDir().mkpath(QFileInfo(p).absolutePath());
    const QString part = p + QStringLiteral(".part");
    QFile f(part);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return failed(QStringLiteral("%1 can't be written: %2").arg(p, f.errorString()), p);
    if (f.write(data) != data.size() || !f.flush() || ::fsync(f.handle()) != 0) {
        const QString e = f.errorString();
        f.close();
        f.remove();
        return failed(QStringLiteral("%1 can't be written: %2").arg(p, e), p);
    }
    f.close();
    if (::rename(QFile::encodeName(part).constData(), QFile::encodeName(p).constData()) != 0) {
        const QString e = QString::fromLocal8Bit(std::strerror(errno));
        QFile::remove(part);
        return failed(QStringLiteral("%1 can't be written: %2").arg(p, e), p);
    }
    return done(p, { { QStringLiteral("bytes"), data.size() } });
}

QVariantMap AppFiles::readTextFile(const QString &path, const QVariantMap &options) const
{
    const QString p = expand(path);
    QFile f(p);
    if (p.isEmpty() || !QFileInfo(p).isFile())
        return failed(QStringLiteral("there's no such file: %1").arg(p), p);
    if (f.size() > 16 * 1024 * 1024)
        return failed(QStringLiteral("%1 is too big for readTextFile (16 MB at most)").arg(p), p);
    if (!f.open(QIODevice::ReadOnly))
        return failed(QStringLiteral("%1 can't be read: %2").arg(p, f.errorString()), p);
    const QByteArray data = f.readAll();
    const QString name = options.value(QStringLiteral("encoding")).toString().toLower();
    QString text;
    if (data.startsWith("\xEF\xBB\xBF")) {
        text = QString::fromUtf8(data.mid(3));
    } else if (data.startsWith("\xFF\xFE")) {
        QStringDecoder dec(QStringConverter::Utf16LE);
        text = dec.decode(data.mid(2));
    } else if (data.startsWith("\xFE\xFF")) {
        QStringDecoder dec(QStringConverter::Utf16BE);
        text = dec.decode(data.mid(2));
    } else if (name == QLatin1String("latin1") || name == QLatin1String("latin-1") || name == QLatin1String("iso-8859-1")) {
        text = QString::fromLatin1(data);
    } else {
        QStringDecoder dec(QStringConverter::Utf8, QStringConverter::Flag::Stateless);
        text = dec.decode(data);
        if (dec.hasError())
            text = QString::fromLatin1(data);
    }
    return done(p, { { QStringLiteral("text"), text } });
}
