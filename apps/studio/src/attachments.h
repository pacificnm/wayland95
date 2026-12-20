#pragma once

#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

// What's sent along with a request to the Assistant: pictures pasted
// (a screenshot on the clipboard) and files attached or dropped on the pane,
// kept in the project's folder, in attachments/ beside the .w95proj, so the
// Assistant can read them again later (project_files) and the chat still
// shows them when it's opened again.
//
// An attachment is { path: "attachments/screenshot-20261220-181500.png" (in
// the project's folder), file: its whole path, name, image: a picture?,
// made: put there by this (a paste or a copy), size }.
//
// `Attachments` in QML (one in the pane); the engines use the static parts.
class Attachments : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // W95_ASSISTANT_DEBUG set: the pane says what it does on stderr (for the tests)
    Q_PROPERTY(bool debug READ debug CONSTANT)

public:
    explicit Attachments(QObject *parent = nullptr);
    bool debug() const { return qEnvironmentVariableIsSet("W95_ASSISTANT_DEBUG"); }

    // is there a picture, or files, on the clipboard?
    Q_INVOKABLE bool clipboardHasAttachment() const;
    // the clipboard's files (copied into attachments/), or its picture
    // (saved there as a PNG); [] when it has neither (only text: paste that)
    Q_INVOKABLE QVariantList pasteClipboard(const QString &projectPath);
    // files (paths or file: URLs) copied into attachments/ (one already in
    // the project's folder is used where it is)
    Q_INVOKABLE QVariantList addFiles(const QString &projectPath, const QVariantList &files);
    // an attachment taken off before it was sent: the copy made for it goes
    Q_INVOKABLE void discard(const QVariantMap &attachment);
    Q_INVOKABLE QString folder(const QString &projectPath) const { return folderFor(projectPath); }

    static QString folderFor(const QString &projectPath);
    static QVariantMap describe(const QString &projectPath, const QString &file, bool made);
    static bool isImage(const QString &file);
    // a picture as a model takes it: at most maxSide pixels a side, PNG (or
    // JPEG when that's still big), base64; false if it can't be read
    static bool imageForModel(const QString &file, QByteArray *base64, QString *mediaType, int maxSide = 1568);
    // the lines that go with the request's text, naming what's attached
    static QString mention(const QVariantList &attachments, bool picturesShown);

private:
    QString uniqueName(const QString &dir, const QString &name) const;
};
