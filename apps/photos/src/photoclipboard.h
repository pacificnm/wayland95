#pragma once

#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

class QJSEngine;
class QQmlEngine;

// Edit > Copy and Paste, as the QML singleton `PhotoClipboard`.
//
// Copy puts the photo on the clipboard twice over: as a picture (image/png
// and friends, for painting programs, documents, chat...) and, when what's
// shown is what's saved, as the file (text/uri-list and the GNOME/KDE
// copied-files formats, so the file manager pastes a copy of the file).
// An edited photo that isn't saved yet goes as a picture only: the file
// on disk isn't what you see.
//
// Paste brings into the gallery's folder whatever photos the clipboard
// holds: picture files copied in the file manager (or here) are copied in,
// and a picture copied in another program is saved as a new PNG.
class PhotoClipboard : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // there's something on the clipboard that Paste can make a photo of
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY canPasteChanged)

public:
    explicit PhotoClipboard(QObject *parent = nullptr);
    static PhotoClipboard *create(QQmlEngine *, QJSEngine *);

    bool canPaste() const { return m_canPaste; }

    // the photo at `path` (as edited, if the editor has it); "" or what
    // went wrong
    Q_INVOKABLE QString copy(const QString &path);
    // into `folder`: { paths: [the new files], error: "" or what went wrong }
    Q_INVOKABLE QVariantMap paste(const QString &folder);

    // a free name in `dir` for `fileName`: itself, else "Copy of NAME",
    // "Copy (2) of NAME"...; for a pasted picture ("Pasted Picture.png"),
    // "Pasted Picture (2).png"...
    static QString freeName(const QString &dir, const QString &fileName, bool copyOf);

signals:
    void canPasteChanged();

private:
    void updateCanPaste();

    bool m_canPaste = false;
};
