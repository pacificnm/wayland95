#pragma once

// What the Studio's Output window and View > Network show for a project,
// kept as files while the Studio has it open, so the Assistant (and Claude,
// win95studio-mcp's studio_output tool) can read them: the app's
// console.log, the mistakes in its code, how it ended (a crash too), the
// compiler's problems, and the requests it made.
//
// $XDG_RUNTIME_DIR/win95studio-panes/<the project's path, hashed>/
//   output.json   { studio (its process), running, updated, lines: [...] }
//   network.json  { studio, updated, entries: [{ time, source, method, url,
//                   status, ms, error, ...headers and bodies }] }
// (each body cut to kBodyChars, the newest kNetworkKept requests)

#include <QDateTime>
#include <QJsonArray>
#include <QString>
#include <QStringList>
#include <QVariantList>

namespace PaneLogs {

constexpr int kBodyChars = 20000;
constexpr int kNetworkKept = 200;

QString folder(const QString &projectPath);
// "" or why not
QString writeOutput(const QString &projectPath, const QStringList &lines, bool running);
QString writeNetwork(const QString &projectPath, const QVariantList &entries);

struct Output
{
    bool found = false;      // the Studio has written one for this project
    bool studioOpen = false; // the Studio that wrote it is still running
    bool running = false;    // the app was running then
    QDateTime updated;
    QStringList lines;
};
Output readOutput(const QString &projectPath);

struct Network
{
    bool found = false;
    bool studioOpen = false;
    QDateTime updated;
    QJsonArray entries;
};
Network readNetwork(const QString &projectPath);

// a request in a line: "3. 14:02:11 shop GET https://... -> 404 (120 ms)"
QString requestLine(int number, const QJsonObject &entry);
// a request in full, as the Network window's lower half shows it
QString requestText(const QJsonObject &entry);

} // namespace PaneLogs
