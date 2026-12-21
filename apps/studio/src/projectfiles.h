#pragma once

// The Studio's Files list (in the Project window): the files in the open
// project's folder (the folder its .w95proj is in), where the user keeps
// plans, specs and notes beside the app. Markdown files open in the Markdown
// Editor; the Assistant reads and writes the same files (project_files).
//
// Every path is relative to the project's folder and stays inside it (links
// followed); the project itself and its database aren't listed or changed
// here.

#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace ProjectFiles {

// the project's folder ("" if the project isn't saved)
QString folder(const QString &projectPath);
// the absolute path of `file` inside the folder, "" if it isn't inside
QString absolute(const QString &projectPath, const QString &file);
// what's in `dir` (inside the folder, "" the folder itself): folders first,
// then files, by name. [{ name, file (relative), folder, size, modified }]
// Hidden files, the project's own files and its database and the Assistant's
// chats (NAME.chats/) are left out.
QVariantList list(const QString &projectPath, const QString &dir = QString());
// "Vinyl Ripper Plan" -> "vinyl-ripper-plan.md" ("" if nothing's left)
QString markdownName(const QString &title);
// a new Markdown file in `dir`, named after `title`, started from a kind of
// page: "plan", "spec" or anything else (a heading only).
// { ok, file, error }
QVariantMap newMarkdown(const QString &projectPath, const QString &dir, const QString &title, const QString &kind);
// the page a new file starts with
QString starter(const QString &title, const QString &kind);
// a new folder ("" or why not)
QString makeFolder(const QString &projectPath, const QString &dir);
// renamed in its folder: { ok, file, error }
QVariantMap rename(const QString &projectPath, const QString &file, const QString &newName);
// moved to the Trash (a folder with what's in it); "" or why not
QString remove(const QString &projectPath, const QString &file);

} // namespace ProjectFiles
