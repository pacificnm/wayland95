#include "photoclipboard.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QMimeData>
#include <QUrl>

#include "photoeditor.h"
#include "photofiles.h"

namespace {

// the picture files on the clipboard
QStringList photoFiles(const QMimeData *mime)
{
    QStringList paths;
    if (!mime || !mime->hasUrls())
        return paths;
    for (const QUrl &url : mime->urls()) {
        if (!url.isLocalFile())
            continue;
        const QString path = url.toLocalFile();
        if (QFileInfo(path).isFile() && PhotoFiles::isPhoto(path))
            paths << path;
    }
    return paths;
}

} // namespace

PhotoClipboard::PhotoClipboard(QObject *parent)
    : QObject(parent)
{
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &PhotoClipboard::updateCanPaste);
    updateCanPaste();
}

PhotoClipboard *PhotoClipboard::create(QQmlEngine *, QJSEngine *)
{
    return new PhotoClipboard;
}

void PhotoClipboard::updateCanPaste()
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    const bool can = mime && (mime->hasImage() || !photoFiles(mime).isEmpty());
    if (can != m_canPaste) {
        m_canPaste = can;
        emit canPasteChanged();
    }
}

QString PhotoClipboard::copy(const QString &path)
{
    if (path.isEmpty())
        return QStringLiteral("There's no photo to copy.");

    QImage image;
    bool asSaved = true;
    PhotoEditor *editor = PhotoEditor::instance();
    if (editor->loaded() && editor->path() == path) {
        image = editor->image();
        asSaved = !editor->modified();
    } else {
        QImageReader reader(path);
        reader.setAutoTransform(true); // upright, as the gallery shows it
        image = reader.read();
        if (image.isNull())
            return QStringLiteral("Cannot copy '%1': %2.")
                .arg(QFileInfo(path).fileName(), reader.errorString());
    }

    auto *mime = new QMimeData;
    mime->setImageData(image);
    if (asSaved && QFileInfo(path).isFile()) {
        const QUrl url = QUrl::fromLocalFile(path);
        mime->setUrls({ url });
        // what GNOME/KDE file managers (and ours) look at to tell copy from cut
        mime->setData(QStringLiteral("x-special/gnome-copied-files"), "copy\n" + url.toEncoded());
        mime->setData(QStringLiteral("application/x-kde-cutselection"), "0");
    }
    QGuiApplication::clipboard()->setMimeData(mime);
    return QString();
}

QString PhotoClipboard::freeName(const QString &dir, const QString &fileName, bool copyOf)
{
    const QDir d(dir);
    if (!d.exists(fileName))
        return fileName;
    if (copyOf) {
        QString name = QStringLiteral("Copy of %1").arg(fileName);
        for (int n = 2; d.exists(name); ++n)
            name = QStringLiteral("Copy (%1) of %2").arg(n).arg(fileName);
        return name;
    }
    const QFileInfo info(fileName);
    const QString base = info.completeBaseName();
    const QString suffix = info.suffix().isEmpty() ? QString() : QLatin1Char('.') + info.suffix();
    QString name;
    int n = 2;
    do {
        name = QStringLiteral("%1 (%2)%3").arg(base).arg(n++).arg(suffix);
    } while (d.exists(name));
    return name;
}

QVariantMap PhotoClipboard::paste(const QString &folder)
{
    QStringList added;
    QString error;
    const QFileInfo dirInfo(folder);
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();

    if (folder.isEmpty() || !dirInfo.isDir()) {
        error = QStringLiteral("There's no folder to paste into.");
    } else if (!dirInfo.isWritable()) {
        error = QStringLiteral("Cannot paste into '%1': the folder is read-only.").arg(dirInfo.fileName());
    } else if (const QStringList files = photoFiles(mime); !files.isEmpty()) {
        // picture files: copies of them, keeping everything (EXIF and all)
        const QDir dir(folder);
        for (const QString &source : files) {
            const QString name = freeName(folder, QFileInfo(source).fileName(), true);
            const QString target = dir.filePath(name);
            if (QFile::copy(source, target))
                added << target;
            else
                error = QStringLiteral("Cannot copy '%1' here.").arg(QFileInfo(source).fileName());
        }
    } else if (mime && mime->hasImage()) {
        // a picture from another program: a new PNG
        const QImage image = qvariant_cast<QImage>(mime->imageData());
        const QString target = QDir(folder).filePath(freeName(folder, QStringLiteral("Pasted Picture.png"), false));
        if (image.isNull())
            error = QStringLiteral("The picture on the clipboard can't be read.");
        else if (image.save(target, "PNG"))
            added << target;
        else
            error = QStringLiteral("Cannot save the pasted picture in '%1'.").arg(dirInfo.fileName());
    } else {
        error = QStringLiteral("There's no picture on the clipboard.");
    }

    return { { QStringLiteral("paths"), added }, { QStringLiteral("error"), error } };
}
