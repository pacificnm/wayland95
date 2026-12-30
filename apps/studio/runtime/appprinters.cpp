#include "appprinters.h"

#include "reportprint.h"
#include "tabprint.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryFile>
#include <QTimer>

#include <functional>
#include <memory>

namespace {

// A command of CUPS's, run without waiting: what it said, or why it couldn't.
void run(QObject *owner, const QString &program, const QStringList &arguments, std::function<void(bool ok, QString out, QString error)> done)
{
    auto *p = new QProcess(owner);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    p->setProcessEnvironment(env);
    p->setStandardInputFile(QProcess::nullDevice());
    const auto once = std::make_shared<bool>(false);
    const auto finish = [p, once, done](bool ok, const QString &error) {
        if (std::exchange(*once, true))
            return;
        done(ok, QString::fromUtf8(p->readAllStandardOutput()), error.isEmpty() && !ok ? QString::fromUtf8(p->readAllStandardError()).trimmed() : error);
        p->deleteLater();
    };
    QObject::connect(p, &QProcess::finished, owner, [finish](int code, QProcess::ExitStatus status) { finish(status == QProcess::NormalExit && code == 0, {}); });
    QObject::connect(p, &QProcess::errorOccurred, owner, [finish](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            finish(false, QObject::tr("The printing system (cups-client) isn't installed."));
    });
    QTimer::singleShot(30000, p, [p] { p->kill(); });
    p->start(program, arguments);
}

} // namespace

void PrinterList::refresh()
{
    run(this, QStringLiteral("lpstat"), { QStringLiteral("-e") }, [this](bool, const QString &out, const QString &error) {
        m_printers = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        m_error = !m_printers.isEmpty() ? QString() : error.isEmpty() ? tr("No printer is set up.") : error;
        run(this, QStringLiteral("lpstat"), { QStringLiteral("-d") }, [this](bool, const QString &said, const QString &) {
            // "system default destination: NAME"
            const QString name = said.section(QLatin1Char(':'), 1).trimmed();
            m_default = m_printers.contains(name) ? name : m_printers.value(0);
            emit found();
        });
    });
}

void PrinterList::print(const QString &file, const QString &printer, int copies, const QString &paper, const QString &title)
{
    QStringList arguments{ QStringLiteral("-d"), printer, QStringLiteral("-n"), QString::number(qBound(1, copies, 99)) };
    if (!title.isEmpty())
        arguments << QStringLiteral("-t") << title;
    if (!paper.isEmpty())
        arguments << QStringLiteral("-o") << QStringLiteral("media=") + paper;
    arguments << QStringLiteral("--") << file;
    run(this, QStringLiteral("lp"), arguments, [this](bool ok, const QString &, const QString &error) {
        emit sent(ok, ok ? QString() : error.isEmpty() ? tr("The printer didn't take it.") : error);
    });
}

QString PrinterList::temporaryFile() const
{
    QTemporaryFile f(QDir::tempPath() + QStringLiteral("/w95print-XXXXXX.pdf"));
    f.setAutoRemove(false);
    return f.open() ? f.fileName() : QString();
}

void PrinterList::removeFile(const QString &path) const
{
    if (path.startsWith(QDir::tempPath() + QStringLiteral("/w95print-")))
        QFile::remove(path);
}

QString PrinterList::usualPaper() const { return ::usualPaper(); }

QVariantMap PrinterList::report(const QString &path, const QVariantMap &report, const QVariantMap &options) const
{
    return printReport(report, options, path);
}
