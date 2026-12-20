#pragma once

#include <QJSValue>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

#include <functional>

class QJSEngine;

// Files an app makes: an MP3's tags, a picture from the web saved and fitted,
// and a file deleted. Each slow one runs off the main thread and answers to a
// function and a Promise, never throwing: { ok: false, error } says what's wrong.
//
//   App.writeTags(mp3, tags, options, function (r) { })     ID3v2.3 (soundfiles.h): r { ok, error, path }
//   App.downloadFile(url, path, { headers, timeout, retries }, function (r) { })
//       GET into PATH.part, renamed when it's all there; redirects followed, a 429 or 503
//       waited out and tried again (as App.http): r { ok, error, status, path, bytes, contentType }
//   App.image.fit(src, out, { size, format, quality, maxBytes }, function (r) { })
//       a picture for a car stereo: inside size x size (500; never made bigger), a JPEG
//       ("jpg"; "png" too) at `quality` (90), lowered step by step until it's under maxBytes
//       (200000): r { ok, error, path, width, height, bytes, quality }. Reads JPEG, PNG, GIF
//       (its first frame), BMP, and WebP where Qt has its plugin
//   App.removeFile(path) -> { ok, error }: one file, never a folder; only in the person's home
//       folder or the app's data folder (and in a test, only in Test.folder)
class AppFiles : public QObject
{
    Q_OBJECT

public:
    AppFiles(QJSEngine *engine, bool testing, QObject *parent);

    // App.image.fit
    Q_INVOKABLE QJSValue fit(const QString &src, const QString &out, const QJSValue &options = QJSValue(),
                             const QJSValue &done = QJSValue());

    QJSValue writeTags(const QString &mp3, const QJSValue &tags, const QJSValue &options, const QJSValue &done);
    QJSValue downloadFile(const QString &url, const QString &path, const QJSValue &options, const QJSValue &done);
    // `allowed`: folders a file may be deleted from (besides home), such as the app's data folder
    QVariantMap removeFile(const QString &path, const QStringList &allowed) const;

    // (the work itself: any thread)
    static QVariantMap fitFile(const QString &src, const QString &out, const QVariantMap &options);

private:
    QJSValue offThread(std::function<QVariantMap()> work, const QJSValue &fn);

    QJSEngine *m_engine;
    bool m_testing;
};
