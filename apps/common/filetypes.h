#pragma once

#include <QList>
#include <QMimeType>
#include <QString>
#include <QStringList>
#include <QVariantList>

#include "desktopentry.h"

// What a file is and what opens it, the freedesktop way, for the file
// manager, Find, the file dialogs and the Run box:
//
//   type     QMimeDatabase, by name and then (no name match, or an
//            ambiguous one) by content: README, a PNG without ".png" and
//            "#!/bin/sh" scripts are told apart
//   icon     one of FileIcon95's kinds ("text", "image", "web"...)
//   program  the MIME Applications spec: [Default Applications] in the
//            mimeapps.list files (the user's, then the system's, each
//            "wayland95-mimeapps.list" before "mimeapps.list"), then the
//            [Added Associations] and programs whose .desktop file lists
//            the type (Wayland 95's own first), less [Removed
//            Associations]; then the same for the type's parents
//            (text/x-python -> text/plain)
namespace FileTypes {

// the file's type; `sniff` false: by name only (no reading)
QMimeType mimeType(const QString &path, bool sniff = true);

// FileIcon95's kind for a type: folder text script web markdown image audio
// video archive pdf document spreadsheet presentation font exec file
QString iconKind(const QMimeType &mime, const QString &path);

struct Info {
    QString iconKind; // FileIcon95's kind
    QString typeText; // the Type column: "Plain text document", "PNG image"
    QString mime;     // "text/plain"
};
Info describe(const QString &path, bool isDir);

// ---- programs --------------------------------------------------------------

// the mimeapps.list files, most important first
QStringList mimeappsLists();
// the program that opens `mime` (a parent type's, if it has none of its
// own); its `path` is empty when nothing does
DesktopEntry defaultApp(const QString &mime);
// every program that opens `mime` or a parent type, the default first
QList<DesktopEntry> appsFor(const QString &mime);
// make `desktopId` the default for `mime`, in the user's mimeapps.list
// (~/.config/mimeapps.list); false if it can't be written
bool setDefaultApp(const QString &mime, const QString &desktopId);

// one of Wayland 95's own programs ("win95notepad"...)
bool isOurs(const DesktopEntry &app);

// run `app` on `files`: "" or what went wrong, for the user. A Terminal=true
// program runs in Terminal; ours run from beside this one in a build tree.
QString launch(const DesktopEntry &app, const QStringList &files, const QString &workDir = QString());

// what a double-click does with a file
struct OpenResult {
    enum Status { Opened, Failed, NoProgram } status = Opened;
    QString message; // Failed: what went wrong
    QString mime;    // NoProgram: the type nothing opens (for Open With)
};
// runs a program (ELF, x bit), launches an executable .desktop file, or
// opens the file in its type's program
OpenResult open(const QString &path);

// for an Open With box: [{ id, name, iconSource, icon, recommended }]: the
// programs that open the type first (recommended), then every other one,
// by name. iconSource is the program's own icon URL, icon the drawn one
// of a Wayland 95 program (MenuIcon's kind)
QVariantList openWithChoices(const QString &mime);

} // namespace FileTypes
