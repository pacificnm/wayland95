#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

// The computer's printers, for a print dialog: CUPS's, through its own lpstat
// and lp (cups-client), without waiting for them.
//
//   refresh()  then found: printers (their names), defaultPrinter; error: why there are none
//   print(file, printer, copies, paper, title)  then sent(ok, error): it's in the queue
class PrinterList : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList printers READ printers NOTIFY found)
    Q_PROPERTY(QString defaultPrinter READ defaultPrinter NOTIFY found)
    Q_PROPERTY(QString error READ error NOTIFY found)

public:
    using QObject::QObject;
    QStringList printers() const { return m_printers; }
    QString defaultPrinter() const { return m_default; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void print(const QString &file, const QString &printer, int copies, const QString &paper, const QString &title);
    // a report's pages into a PDF (reportprint.h)
    Q_INVOKABLE QVariantMap report(const QString &path, const QVariantMap &report, const QVariantMap &options) const;
    // a new file's name in the temporary folder, only this user's; removed with removeFile
    Q_INVOKABLE QString temporaryFile() const;
    Q_INVOKABLE void removeFile(const QString &path) const;
    // what's usual here: "Letter" or "A4"
    Q_INVOKABLE QString usualPaper() const;

signals:
    void found();
    void sent(bool ok, const QString &error);

private:
    QStringList m_printers;
    QString m_default, m_error;
};
