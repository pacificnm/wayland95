#pragma once

// An app's help: pages of Markdown kept beside the project, in a folder
// named after it (money.w95proj's in money.help/), with any pictures they
// show. index.md is the first page (F1). The Studio lists them in the
// Project window and opens them in the Markdown Editor; the Assistant
// writes them with the help_pages tool; the compiler puts them in the
// program, and App.showHelp() shows them in the Markdown Reader.

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

namespace HelpPages {

QString folder(const QString &projectPath);
// "Paying a Bill" -> "paying-a-bill.md"; "notes.md" stays; "" if nothing's left
QString fileName(const QString &page);
// the pages: index.md first, then by name
QStringList pages(const QString &projectPath);
// [{ file, title }] (its title: the first heading, else the file's name)
QVariantList list(const QString &projectPath);
QString titleOf(const QString &markdown, const QString &file);
QString read(const QString &projectPath, const QString &page);
// written (the folder made); "" or why not
QString write(const QString &projectPath, const QString &page, const QString &markdown);
bool remove(const QString &projectPath, const QString &page);
// the links in a page to pages or pictures that aren't there
QStringList brokenLinks(const QString &projectPath, const QString &markdown);
// for the program: { pages: { "index.md": markdown }, files: { "shot.png": base64 } }
// ({} if there's no help); `problems` gets what's too big
QJsonObject bundle(const QString &helpFolder, QStringList *problems = nullptr);

} // namespace HelpPages
