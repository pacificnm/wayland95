#include "attachments.h"

#include <QBuffer>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QMimeData>
#include <QUrl>

Attachments::Attachments(QObject *parent)
    : QObject(parent)
{
}

QString Attachments::folderFor(const QString &projectPath)
{
    if (projectPath.isEmpty())
        return {};
    return QFileInfo(projectPath).absoluteDir().absoluteFilePath(QStringLiteral("attachments"));
}

bool Attachments::isImage(const QString &file)
{
    static const QStringList pictures{ QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
                                       QStringLiteral("gif"), QStringLiteral("webp"), QStringLiteral("bmp") };
    return pictures.contains(QFileInfo(file).suffix().toLower()) && !QImageReader::imageFormat(file).isEmpty();
}

QVariantMap Attachments::describe(const QString &projectPath, const QString &file, bool made)
{
    const QFileInfo info(file);
    const QDir root = QFileInfo(projectPath).absoluteDir();
    return { { QStringLiteral("path"), root.relativeFilePath(info.absoluteFilePath()) },
             { QStringLiteral("file"), info.absoluteFilePath() },
             { QStringLiteral("name"), info.fileName() },
             { QStringLiteral("image"), isImage(file) },
             { QStringLiteral("made"), made },
             { QStringLiteral("size"), info.size() } };
}

QString Attachments::uniqueName(const QString &dir, const QString &name) const
{
    const QFileInfo info(name);
    const QString base = info.completeBaseName().isEmpty() ? QStringLiteral("file") : info.completeBaseName();
    const QString suffix = info.suffix().isEmpty() ? QString() : QLatin1Char('.') + info.suffix();
    QString candidate = base + suffix;
    for (int i = 2; QFileInfo::exists(QDir(dir).absoluteFilePath(candidate)); ++i)
        candidate = QStringLiteral("%1-%2%3").arg(base).arg(i).arg(suffix);
    return QDir(dir).absoluteFilePath(candidate);
}

static QStringList localFiles(const QMimeData *mime)
{
    QStringList files;
    if (!mime || !mime->hasUrls())
        return files;
    for (const QUrl &u : mime->urls()) {
        if (u.isLocalFile() && QFileInfo(u.toLocalFile()).isFile())
            files << u.toLocalFile();
    }
    return files;
}

bool Attachments::clipboardHasAttachment() const
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    return mime && (!localFiles(mime).isEmpty() || mime->hasImage());
}

QVariantList Attachments::pasteClipboard(const QString &projectPath)
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    if (!mime || projectPath.isEmpty())
        return {};
    const QStringList files = localFiles(mime);
    if (!files.isEmpty()) {
        QVariantList list;
        for (const QString &f : files)
            list << f;
        return addFiles(projectPath, list);
    }
    if (!mime->hasImage())
        return {};
    const QImage image = qvariant_cast<QImage>(mime->imageData());
    if (image.isNull())
        return {};
    const QString dir = folderFor(projectPath);
    if (!QDir().mkpath(dir))
        return {};
    const QString file = uniqueName(dir, QStringLiteral("screenshot-%1.png")
                                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))));
    if (!image.save(file, "PNG"))
        return {};
    return { describe(projectPath, file, true) };
}

QVariantList Attachments::addFiles(const QString &projectPath, const QVariantList &files)
{
    QVariantList out;
    if (projectPath.isEmpty())
        return out;
    const QString dir = folderFor(projectPath);
    const QString root = QFileInfo(QFileInfo(projectPath).absolutePath()).canonicalFilePath();
    for (const QVariant &v : files) {
        QString f = v.toString();
        if (f.startsWith(QLatin1String("file:")))
            f = QUrl(f).toLocalFile();
        const QFileInfo info(f);
        if (f.isEmpty() || !info.isFile())
            continue;
        // (already in the project's folder: used where it is)
        const QString real = info.canonicalFilePath();
        if (!root.isEmpty() && real.startsWith(root + QLatin1Char('/'))) {
            out << describe(projectPath, real, false);
            continue;
        }
        if (!QDir().mkpath(dir))
            continue;
        const QString to = uniqueName(dir, info.fileName());
        if (QFile::copy(info.absoluteFilePath(), to))
            out << describe(projectPath, to, true);
    }
    return out;
}

void Attachments::discard(const QVariantMap &attachment)
{
    if (!attachment.value(QStringLiteral("made")).toBool())
        return;
    const QString file = attachment.value(QStringLiteral("file")).toString();
    // (only what was put in an attachments folder)
    if (QFileInfo(file).absoluteDir().dirName() == QLatin1String("attachments"))
        QFile::remove(file);
}

bool Attachments::imageForModel(const QString &file, QByteArray *base64, QString *mediaType, int maxSide)
{
    QImageReader reader(file);
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull())
        return false;
    if (image.width() > maxSide || image.height() > maxSide)
        image = image.scaled(maxSide, maxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    QString type = QStringLiteral("image/png");
    // (a photo: smaller as a JPEG; the API takes 5 MB at most)
    if (bytes.size() > 3 * 1024 * 1024) {
        bytes.clear();
        buffer.seek(0);
        image.convertToFormat(QImage::Format_RGB32).save(&buffer, "JPEG", 85);
        type = QStringLiteral("image/jpeg");
    }
    *base64 = bytes.toBase64();
    *mediaType = type;
    return true;
}

QString Attachments::mention(const QVariantList &attachments, bool picturesShown)
{
    if (attachments.isEmpty())
        return {};
    QStringList lines;
    for (const QVariant &v : attachments) {
        const QVariantMap a = v.toMap();
        const bool image = a.value(QStringLiteral("image")).toBool();
        lines << QStringLiteral("- %1%2").arg(a.value(QStringLiteral("path")).toString(),
                                              image ? (picturesShown ? QStringLiteral(" (a picture: it's with this message)")
                                                                     : QStringLiteral(" (a picture)"))
                                                    : QString());
    }
    return QStringLiteral("\n\n(Attached, saved in the project's folder; project_files reads them:\n%1)").arg(lines.join(QLatin1Char('\n')));
}
